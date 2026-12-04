#pragma once

// Seule source de vérité de l'écran du tuner (règle 2) : états des touches,
// appuis longs, minuteries, popups et mémorisation. Ses commandes sont les mêmes
// pour les trois façades (§2.4). Sans fenêtre ni réseau : testable seul

#include "radio_view.h"
#include "vu_ballistics.h"
#include "radio/radio_backend.h"
#include "plugins/common/bluetooth/bluetooth_picker.h"

#include <chrono>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace webradio {

// Entrée de l'utilisateur, déposée depuis le thread graphique. Cibles : power,
// cd, country, previous, next, play, stop, mute, preset1 à preset8, ok
struct RadioInput {
    enum class Type {
        PointerDown,
        PointerUp,
        PointerCancel,
        StationSteps,   // index : crans du bouton STATION, positif : sens horaire
        VolumeDelta,    // index : variation du volume (bouton VOLUME, molette)
        ListSelect,     // index : pays choisi d'un clic
        ListScroll,     // index : lignes, positif vers le bas
        Key             // text : KeyboardEvent.key ; ctrl, shift
    };
    Type type{Type::PointerDown};
    std::string text;
    int index{0};
    bool ctrl{false};
    bool shift{false};
};

struct RadioSettings {
    std::string preferredCountry{"FR"};
};

struct RadioHooks {
    std::function<void(const std::string&)> switchSource;   // touches CD et USB (§3.12)
    std::function<void()> quit;           // Ctrl+Q
    std::function<void(bool)> powerChanged;
    std::function<void(const std::string&)> log;
};

class RadioUiController {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    RadioUiController(IRadioBackend& backend, RadioSettings settings, RadioHooks hooks);
    ~RadioUiController();

    // Appelable depuis n'importe quel thread
    void enqueueInput(const RadioInput& input);

    // Les appels suivants viennent tous du même thread
    void tick(TimePoint now);
    // Marche et veille (§3.9) ; `resume` : relance la dernière station
    void powerOn(bool resume = true);
    void powerOff();
    bool isOn() const { return power_; }
    // Enregistre l'état sans attendre
    void flush();
    RadioView view() const;
    bool quitRequested() const { return quit_; }

    static constexpr auto kLongPress = std::chrono::milliseconds(2000);
    static constexpr auto kTuneDelay = std::chrono::milliseconds(600);
    static constexpr auto kMessage = std::chrono::milliseconds(2000);
    static constexpr auto kRecordLed = std::chrono::milliseconds(1000);
    static constexpr auto kSplash = std::chrono::milliseconds(1500);
    static constexpr auto kSaveDelay = std::chrono::milliseconds(300);
    // Rotation rapide du bouton STATION : à partir de ce nombre de crans par
    // seconde, chaque cran avance de kFastStep stations
    static constexpr int kFastNotches = 6;
    static constexpr int kFastStep = 4;
    static constexpr int kNotchDegrees = 15;   // 24 crans par tour

private:
    void handle(const RadioInput& input);
    void handle(const RadioEvent& event);
    void pointerDown(const std::string& target);
    void pointerUp(const std::string& target);
    void key(const RadioInput& input);
    void activate(const std::string& target);
    void stationSteps(int notches);
    void move(int delta);             // commande de ⏮ et ⏭
    void select(const Station& station);
    void tune();                      // lit la station choisie
    void playPause();
    void stopPlayback();
    void toggleMute();
    void changeVolume(int delta);
    void recall(int preset);
    void store(int preset);
    void showMessage(const std::string& text);
    void openCountries();
    void closeCountries();
    // Liste des enceintes Bluetooth : la popup des pays lui sert de fenêtre
    void openBluetooth();
    void syncBluetooth();
    void closeBluetooth();
    void fillCountries();
    void moveCountry(int lines);
    void moveInstruments();
    void jumpToLetter(char letter);
    void chooseCountry(int index);
    void loadBand();
    void changed();                   // état à enregistrer
    std::string activeCountry() const;

    IRadioBackend& backend_;
    RadioSettings settings_;
    RadioHooks hooks_;
    RadioState saved_;
    TimePoint now_{};
    bool quit_{false};
    bool power_{false};

    std::mutex queueMutex_;
    std::deque<RadioInput> inputs_;

    std::string pressed_;
    TimePoint pressedAt_{};
    bool longPressDone_{false};

    std::optional<Station> selected_;
    bool wantPlay_{false};
    TimePoint tuneAt_{};              // connexion différée ; nul : aucune
    TimePoint splashUntil_{};
    bool resumeAfterSplash_{false};

    StreamState state_{StreamState::Stopped};
    StreamInfo info_;
    std::string streamTitle_;
    std::string tunedUuid_;           // station à laquelle se rapportent info_ et le titre
    StreamSnapshot snapshot_;

    Band band_;
    bool bandLoading_{false};
    bool bandOffline_{false};
    std::vector<Country> countries_;
    bool countriesLoaded_{false};
    CountryPopupView popup_;
    cdpbt::BluetoothPicker bluetooth_;
    bool btMode_{false};     // popup_ montre la liste Bluetooth
    bool popupSelectionMoved_{false};

    NetworkInfo network_;
    std::vector<std::string> decoderLines_;
    bool decoderPopup_{false};
    bool decoderShown_{false};        // une fois par session

    std::string message_;
    TimePoint messageUntil_{};
    TimePoint volumeUntil_{};
    TimePoint recordUntil_{};
    TimePoint dirtySince_{};
    std::deque<TimePoint> notches_;
    int stationNotches_{0};           // position du bouton STATION

    std::string logoUuid_;
    std::string logo_;
    // Logos reçus, par station (miniatures des mémoires) ; une valeur vide : aucune image
    std::map<std::string, std::shared_ptr<const std::string>> logos_;
    std::set<std::string> thumbnailAsked_;
    void askThumbnails();
    std::vector<int> spectrum_;
    VuNeedle needles_[2];
    DialNeedle dial_;
    TimePoint needlesAt_{};
};

} // namespace webradio
