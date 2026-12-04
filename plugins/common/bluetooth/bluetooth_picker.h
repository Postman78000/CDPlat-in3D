#pragma once

// Choix de la sortie Bluetooth, commun aux trois appareils (lecteur de CD, tuner, lecteur USB).
//
// Le Bluetooth vit dans le moteur du lecteur de CD (IPlayerEngine) : recherche des enceintes,
// appairage, connexion et routage du son, qui est ensuite partagé par les trois appareils. Cette
// bibliothèque en donne la même interface à chacun :
//   - Hub : un seul par processus. Le lecteur de CD y branche son moteur et lui transmet les
//     événements Bluetooth du moteur (le moteur n'a qu'un seul récepteur d'événements) ;
//   - BluetoothPicker : la liste des enceintes d'un appareil (appui court sur la touche Bluetooth,
//     même déroulement que sur le lecteur de CD : recherche, liste terminée par « Annuler »,
//     choix, connexion). Il n'est modifié que depuis le fil de l'interface (tick) ; les
//     événements arrivent par une file.
// Sans moteur branché (tests, appareil seul), la liste n'est pas proposée.
//
// L'écoute d'une télécommande Bluetooth (appui long) et son code PIN restent propres au lecteur
// de CD.

#include "core/plugin_interface.h"

#include <algorithm>
#include <chrono>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace cdpbt {

// Commandes du moteur (core/player_engine.cpp)
constexpr char kScanOutputs = 'O';
constexpr char kCancelSelection = 'X';
constexpr int kMaxSelectable = 26;
constexpr const char* kCancelLabel = "Annuler";

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

constexpr auto kTimeout = std::chrono::milliseconds(30000);   // recherche ou connexion sans réponse
constexpr auto kListGuard = std::chrono::milliseconds(250);   // un contact tout juste arrivé n'élit rien

// État affichable de la liste
struct PickerView {
    bool visible{false};
    bool loading{false};            // recherche ou connexion en cours
    bool connected{false};          // une sortie Bluetooth est connectée (témoin de la touche)
    std::vector<std::string> names; // « Annuler » en dernier
    int selected{0};
};

class Hub {
public:
    static Hub& instance() {
        static Hub hub;
        return hub;
    }

    // Moteur du lecteur de CD ; nul : pas de Bluetooth pour les autres appareils
    void bind(IPlayerEngine* engine) {
        std::lock_guard<std::mutex> lock(mutex_);
        engine_ = engine;
    }
    IPlayerEngine* engine() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return engine_;
    }
    // Adresse de la sortie préférée (fournie par le lecteur de CD) ; vide : inconnue
    void setPreferredOutput(std::function<std::string()> preferred) {
        std::lock_guard<std::mutex> lock(mutex_);
        preferred_ = std::move(preferred);
    }
    std::string preferredOutput() const {
        std::function<std::string()> preferred;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            preferred = preferred_;
        }
        return preferred ? preferred() : std::string();
    }
    bool available() const {
        IPlayerEngine* e = engine();
        return e && (e->capabilities() & IPlayerEngine::CAP_BLUETOOTH) != 0;
    }
    bool connected() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return connected_;
    }

    // Appelé depuis le fil du moteur par le récepteur d'événements du lecteur de CD
    void publish(const PlayerEvent& event) {
        std::vector<std::function<void(const PlayerEvent&)>> listeners;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (event.type == PlayerEvent::BLUETOOTH_CONNECTED) {
                connected_ = true;
            } else if (event.type == PlayerEvent::BLUETOOTH_DISCONNECTED) {
                connected_ = false;
            }
            for (const auto& entry : listeners_) {
                listeners.push_back(entry.second);
            }
        }
        for (const auto& listener : listeners) {
            listener(event);
        }
    }

    int subscribe(std::function<void(const PlayerEvent&)> listener) {
        std::lock_guard<std::mutex> lock(mutex_);
        listeners_.emplace_back(++lastId_, std::move(listener));
        return lastId_;
    }
    void unsubscribe(int id) {
        std::lock_guard<std::mutex> lock(mutex_);
        listeners_.erase(std::remove_if(listeners_.begin(), listeners_.end(),
                                        [id](const auto& entry) { return entry.first == id; }),
                         listeners_.end());
    }

    // Pour les tests : état initial
    void reset() {
        std::lock_guard<std::mutex> lock(mutex_);
        engine_ = nullptr;
        preferred_ = nullptr;
        connected_ = false;
    }

private:
    Hub() = default;
    mutable std::mutex mutex_;
    IPlayerEngine* engine_{nullptr};
    std::function<std::string()> preferred_;
    bool connected_{false};
    int lastId_{0};
    std::vector<std::pair<int, std::function<void(const PlayerEvent&)>>> listeners_;
};

class BluetoothPicker {
public:
    // `preferred` : adresse de la sortie préférée, sélectionnée d'office dans la liste (à défaut,
    // celle que le lecteur de CD a déclarée au Hub)
    explicit BluetoothPicker(std::function<std::string()> preferred = {})
        : preferred_(std::move(preferred)) {
        subscription_ = Hub::instance().subscribe([this](const PlayerEvent& event) {
            std::lock_guard<std::mutex> lock(queueMutex_);
            events_.push_back(event);
        });
    }
    ~BluetoothPicker() { Hub::instance().unsubscribe(subscription_); }
    BluetoothPicker(const BluetoothPicker&) = delete;
    BluetoothPicker& operator=(const BluetoothPicker&) = delete;

    bool available() const { return Hub::instance().available(); }

    // Appui court sur la touche Bluetooth : recherche des enceintes. false : Bluetooth absent
    bool open(TimePoint now) {
        IPlayerEngine* engine = Hub::instance().engine();
        if (!engine || !available()) {
            return false;
        }
        now_ = now;
        view_ = {};
        view_.visible = true;
        view_.loading = true;
        view_.connected = Hub::instance().connected();
        since_ = now;
        devices_.clear();
        engine->executeCommand(kScanOutputs);
        return true;
    }

    // « Annuler » ou Échap : ferme la liste et abandonne la sélection du moteur
    void cancel() {
        if (!view_.visible) {
            return;
        }
        view_ = {};
        view_.connected = Hub::instance().connected();
        if (IPlayerEngine* engine = Hub::instance().engine()) {
            engine->executeCommand(kCancelSelection);
        }
    }

    // Ferme sans rien dire au moteur (changement d'appareil, mise en veille)
    void close() {
        view_.visible = false;
        view_.loading = false;
    }

    void move(int lines) {
        if (!view_.visible || view_.loading || view_.names.empty()) {
            return;
        }
        view_.selected =
            std::clamp(view_.selected + lines, 0, static_cast<int>(view_.names.size()) - 1);
    }

    // Choix d'une ligne (le dernier est « Annuler »). Ignoré pendant la recherche et juste après
    // l'apparition de la liste
    void choose(int index, TimePoint now) {
        now_ = now;
        const int count = static_cast<int>(view_.names.size());
        if (!view_.visible || view_.loading || index < 0 || index >= count ||
            now - listShownAt_ < kListGuard) {
            return;
        }
        view_.selected = index;
        if (index == count - 1) {
            cancel();
            return;
        }
        IPlayerEngine* engine = Hub::instance().engine();
        if (!engine || index >= kMaxSelectable) {
            close();
            return;
        }
        engine->selectBluetoothDevice(index);
        view_.loading = true;   // connexion en cours
        since_ = now;
    }

    // Une ligne à la fois, depuis le fil de l'interface
    void tick(TimePoint now) {
        now_ = now;
        std::deque<PlayerEvent> events;
        {
            std::lock_guard<std::mutex> lock(queueMutex_);
            events.swap(events_);
        }
        for (const PlayerEvent& event : events) {
            handle(event);
        }
        if (view_.visible && view_.loading && now - since_ >= kTimeout) {
            view_ = {};
            view_.connected = Hub::instance().connected();
        }
        if (!view_.visible) {
            view_.connected = Hub::instance().connected();
        }
    }

    const PickerView& view() const { return view_; }
    bool visible() const { return view_.visible; }
    // Échec de connexion depuis le dernier appel (une seule fois)
    bool takeFailure() {
        const bool failed = failed_;
        failed_ = false;
        return failed;
    }

private:
    void handle(const PlayerEvent& event) {
        switch (event.type) {
            case PlayerEvent::BLUETOOTH_DEVICE_LIST:
                if (view_.visible && view_.loading) {
                    showList(event.bluetoothDevices);
                }
                break;
            case PlayerEvent::BLUETOOTH_CONNECTED:
            case PlayerEvent::BLUETOOTH_DISCONNECTED:
                // Connexion obtenue, perdue ou abandonnée : la liste se ferme
                view_ = {};
                view_.connected = event.type == PlayerEvent::BLUETOOTH_CONNECTED;
                break;
            case PlayerEvent::PLAYER_ERROR:
                if (event.errorDomain == 1) {
                    view_ = {};
                    view_.connected = Hub::instance().connected();
                    failed_ = true;
                }
                break;
            default:
                break;
        }
    }

    void showList(const std::vector<BluetoothDeviceInfo>& devices) {
        devices_ = devices;
        view_.names.clear();
        for (const BluetoothDeviceInfo& device : devices) {
            view_.names.push_back(device.name.empty() ? device.address : device.name);
        }
        view_.names.push_back(kCancelLabel);
        view_.selected = 0;
        const std::string preferred = preferred_ ? preferred_() : Hub::instance().preferredOutput();
        if (!preferred.empty()) {
            for (size_t i = 0; i < devices.size(); ++i) {
                if (devices[i].address == preferred || devices[i].name == preferred) {
                    view_.selected = static_cast<int>(i);
                    break;
                }
            }
        }
        view_.loading = false;
        listShownAt_ = now_;
    }

    std::function<std::string()> preferred_;
    int subscription_{0};
    std::mutex queueMutex_;
    std::deque<PlayerEvent> events_;
    PickerView view_;
    std::vector<BluetoothDeviceInfo> devices_;
    TimePoint now_{};
    TimePoint since_{};
    TimePoint listShownAt_{};
    bool failed_{false};
};

} // namespace cdpbt
