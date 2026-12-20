#pragma once

// Machine d'état de l'interface, sans WebView ni pixels.
// Portage de la logique de LCDInterfacePlugin (plugin framebuffer).

#include "plugins/common/ui_pack/delays.h"
#include "layout_model.h"
#include "plugins/common/ui_pack/messages.h"
#include "../../../core/plugin_interface.h"
#include "core/system_volume.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace cdpui {

// Entrée de l'utilisateur, déposée depuis le thread graphique
struct UiInput {
    enum class Type {
        PointerDown,     // target = nom du widget
        PointerUp,
        PointerCancel,
        BtSelect,        // index = ligne choisie dans la liste
        BtScroll,        // index = nombre de lignes (+ vers le bas)
        PinKey,          // text = "0".."9", "EFF" ou "OK"
        IrValidate,
        IrCancel,
        Key,             // text = KeyboardEvent.key, ctrl
        Volume,          // index = volume voulu (0 à 100), par le curseur
        VolumeStep,      // index = pas du volume (molette, flèches)
        ChooseBluetooth, // liste des sorties Bluetooth (fenêtre de configuration)
        PairRemote,      // écoute d'une nouvelle télécommande Bluetooth (fenêtre de configuration)
        LearnIr          // apprentissage de la télécommande infrarouge (fenêtre de configuration)
    };
    Type type{Type::PointerDown};
    std::string text;
    int index{0};
    bool ctrl{false};
};

// Effets de bord, remplaçables dans les tests
struct UiHooks {
    std::function<bool(const std::string& pin)> savePin;
    std::function<std::string()> preferredBluetoothAddress;
    std::function<void(const std::string& releaseId, const std::string& artist,
                       const std::string& album)> requestCover;
    std::function<void()> clearCover;
    std::function<void(const std::string& message)> log;
    // Boutons « tuner » et « usb », Ctrl+Tab : bascule vers l'appareil désigné
    // (« radio » ou « usb »), faite par l'hôte
    std::function<void(const std::string&)> switchSource;
    // Volume de l'appareil physique ; nul : volume propre au lecteur
    std::shared_ptr<cdp::ISystemVolume> systemVolume;
};

// Disque en place, tel que le moteur l'a décrit. Vide appareil éteint ou sans disque
struct CdDisc {
    std::string artist;
    std::string album;
    std::vector<std::string> titles;
    std::vector<int> durations;     // secondes
    int trackCount{0};
    int currentTrack{0};
    int seconds{0};                 // temps écoulé de la piste
    bool playing{false};
    bool paused{false};
};

class UiController {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    UiController(IPlayerEngine& engine, LayoutModel layout, UiHooks hooks, bool debugKeys = false);

    // Source des textes (EF-TXT-09) : le pack en 3D, les fichiers de messages du web en 2D. Sans
    // appel, le pack d'interface partagé
    void setMessages(const cdpack::MessageSource& messages) { messages_ = &messages; }

    // Délai entre la mise sous tension et la détection du disque (500 ms par défaut)
    void setDetectDelay(std::chrono::milliseconds delay) { detectDelay_ = delay; }

    // Appelables depuis n'importe quel thread
    void enqueueEvent(const PlayerEvent& event);
    void enqueueInput(const UiInput& input);

    // Tout l'état n'est modifié que par tick(), toujours depuis le même thread
    void tick(TimePoint now);
    nlohmann::json viewModel() const;
    CdDisc disc() const;
    // Marche et veille demandées par l'hôte lors d'une bascule, depuis le thread
    // de tick(). L'extinction est immédiate, sans compte à rebours, et rend la
    // sortie audio
    bool isOn() const { return isPowerOn(); }
    void switchOn();
    void switchOff();
    bool quitRequested() const { return quit_; }

private:
    std::string tr(const std::string& key, const cdpack::MessageParams& params = {}) const {
        return (messages_ ? *messages_ : cdpack::packMessages()).message(key, params);
    }
    const cdpack::MessageSource* messages_{nullptr};


    struct Button {
        ButtonSpec spec;
        bool on{false};
        bool enabled{false};
        bool pressed{false};
        TimePoint pressStart{};
        TimePoint autoOffAt{};
    };

    struct BtPopup {
        bool visible{false};
        bool loading{false};
        std::vector<BluetoothDeviceInfo> items;   // "Annuler" en dernier
        int selected{-1};
        TimePoint loadingSince{};
        TimePoint listShownAt{};
    };

    struct PinPopup {
        bool visible{false};
        std::string digits;
    };

    struct IrPopup {
        bool visible{false};
        bool decision{false};
        std::string button;
        std::string status;
        int step{0};
        int total{0};
    };

    Button* findButton(const std::string& name);
    const Button* findButton(const std::string& name) const;
    bool isPowerOn() const;
    bool hasCapability(unsigned capability) const;

    void handleEvent(const PlayerEvent& event);
    void handleInput(const UiInput& input);
    void handlePointerDown(const std::string& target);
    void handlePointerUp(const std::string& target);
    void handleKey(const std::string& key, bool ctrl);
    void handleBtSelect(int index);
    void handlePinKey(const std::string& key);
    void handleIrEvent(const PlayerEvent& event);
    void handleRemoteCommand(char command);
    void changeVolume(int volume);
    void toggleMute();
    void showVolume();
    void applyVolume(int volume);     // réglage vers le système ou le moteur
    void followSystemVolume();        // réglage fait en dehors du programme

    void toggleButton(Button& button);
    void applyPowerState(bool on, bool detectDisc);
    void enableControls();
    void forgetDisc();

    void bluetoothButtonReleased();
    void triggerBluetoothOutputSelection();
    void triggerBluetoothInputSelection();
    void startBluetoothListening();
    void stopBluetoothListening();
    void setBluetoothButton(bool on);
    void applyBluetoothStateAfterFailure();
    void bluetoothConnectionFailed();
    void showDeviceList(const std::vector<BluetoothDeviceInfo>& devices);
    void closeBluetoothPopups();

    void showMessage(const std::string& text);
    void lcdShowDisc();
    void lcdShowPlayback(int track, int seconds);
    void requestCover();
    void send(char command);
    void runTimers();

    IPlayerEngine& engine_;
    LayoutModel layout_;
    UiHooks hooks_;
    const bool debugKeys_;
    TimePoint now_{};
    bool quit_{false};

    std::mutex queueMutex_;
    std::deque<PlayerEvent> events_;
    std::deque<UiInput> inputs_;

    std::vector<Button> buttons_;
    std::string pressedButton_;

    // Power
    TimePoint powerOffUntil_{};
    TimePoint detectDiscAt_{};
    std::chrono::milliseconds detectDelay_{cdpack::delays().cd.powerOnDetect};

    // LCD
    std::string lcdTop_;      // texte d'accueil posé par le constructeur (cd.afficheur.pret_haut)
    std::string lcdBottom_;
    std::string message_;
    TimePoint messageUntil_{};
    bool debugLcdHidden_{false};

    // Disque
    std::string artist_, album_, releaseId_, requestedCover_;
    std::vector<std::string> trackTitles_;
    std::vector<int> trackDurations_;
    int trackCount_{0};
    int currentTrack_{0};
    int positionSeconds_{0};
    int lookupStatus_{PlayerEvent::LOOKUP_NONE};

    // Volume et muet : ceux du système ou, à défaut, du moteur ; ici, leur reflet pour l'affichage
    cdp::VolumeLink systemVolume_;
    int volume_{100};
    bool muted_{false};

    // Bluetooth
    bool btListening_{false};
    bool paused_{false};              // lecture en pause (voyant Lecture/Pause clignotant)
    bool btBlinkOn_{false};
    bool btAnyConnected_{false};
    bool btPreferredConnected_{false};
    TimePoint btListenUntil_{};
    TimePoint btNextBlink_{};

    BtPopup bt_;
    PinPopup pin_;
    IrPopup ir_;
};

} // namespace cdpui
