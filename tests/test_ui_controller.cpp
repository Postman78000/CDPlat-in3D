// Contrôleur d'interface : moteur factice et horloge simulée
#include "../core/disc_state_replay.h"
#include "../core/media_watch.h"
#include "../plugins/common/cd/layout_model.h"
#include "../plugins/common/cd/ui_controller.h"
#include "../plugins/common/cd/volume_slider.h"
#include "../style/adaptateurs/cd_adapter.h"
#include "test_check.h"
#include "fake_system_volume.h"

#include <fstream>
#include <memory>
#include <sstream>

using namespace cdpui;
using std::chrono::milliseconds;
using Type = UiInput::Type;

namespace {

class MockEngine : public IPlayerEngine {
public:
    std::string commands;
    std::vector<int> selections;
    int irStarted{0}, irCancelled{0}, irCommitted{0};
    unsigned caps{CAP_BLUETOOTH | CAP_IR | CAP_CD | CAP_AUDIO};

    int standbys{0};
    void enterStandby() override { ++standbys; }
    void executeCommand(char cmd) override { commands += cmd; }
    bool isCDInitialized() const override { return false; }
    bool isPlaying() const override { return false; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 0; }
    void setEventCallback(std::function<void(const PlayerEvent&)>) override {}
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    void startIrLearning() override { ++irStarted; }
    void cancelIrLearning() override { ++irCancelled; }
    void commitIrLearning() override { ++irCommitted; }
    bool irSensorPresent() const override { return irSensor; }
    bool irSensor{false};
    void selectBluetoothDevice(int index) override { selections.push_back(index); }
    unsigned capabilities() const override { return caps; }
    int vol{100};
    bool muted{false};
    void setVolume(int v) override { vol = v; }
    void setMuted(bool m) override { muted = m; }
    int volume() const override { return vol; }
    bool isMuted() const override { return muted; }

    std::string take() {
        std::string out;
        out.swap(commands);
        return out;
    }
};

struct Fixture {
    MockEngine engine;
    std::string savedPin;
    std::string preferred;
    std::vector<std::string> covers;
    int coverCleared{0};
    std::unique_ptr<UiController> ui;
    UiController::TimePoint now{milliseconds(1000000)};

    explicit Fixture(const LayoutModel& layout, bool debug = false,
                     std::shared_ptr<cdp::ISystemVolume> system = nullptr) {
        UiHooks hooks;
        hooks.systemVolume = std::move(system);
        hooks.savePin = [this](const std::string& pin) { savedPin = pin; return true; };
        hooks.preferredBluetoothAddress = [this] { return preferred; };
        hooks.requestCover = [this](const std::string& id, const std::string&, const std::string&) {
            covers.push_back(id);
        };
        hooks.clearCover = [this] { ++coverCleared; };
        ui = std::make_unique<UiController>(engine, layout, hooks, debug);
        ui->tick(now);
    }

    void advance(int ms) {
        now += milliseconds(ms);
        ui->tick(now);
    }
    void input(Type type, const std::string& text = "", int index = 0, bool ctrl = false) {
        ui->enqueueInput(UiInput{type, text, index, ctrl});
        ui->tick(now);
    }
    void click(const std::string& target, int held = 100) {
        input(Type::PointerDown, target);
        advance(held);
        input(Type::PointerUp, target);
    }
    void event(const PlayerEvent& e) {
        ui->enqueueEvent(e);
        ui->tick(now);
    }
    nlohmann::json vm() const { return ui->viewModel(); }
    bool on(const char* name) const { return vm()["buttons"][name]["on"]; }
    bool enabled(const char* name) const { return vm()["buttons"][name]["enabled"]; }
    void powerOn() {
        click("power");
        advance(600);
        engine.take();
    }
};

PlayerEvent make(PlayerEvent::Type type, int value = 0, bool flag = false,
                 const std::string& text = "") {
    PlayerEvent e{type, value, flag, text};
    return e;
}

void testLayout(const LayoutModel& layout) {
    CHECK(layout.button("play") && layout.button("play")->keyEvent == 'p');
    CHECK(layout.button("next") && layout.button("next")->momentary);
    CHECK(layout.button("tuner") && !layout.button("tuner")->disabled);
    CHECK(layout.button("tuner")->momentary && layout.button("tuner")->keyEvent == '\0');
    CHECK(layout.bluetooth.scanInput == 'I' && layout.bluetooth.scanOutput == 'O');
    CHECK(layout.bluetooth.cancelSelection == 'X');
    CHECK(layout.equalizerColumns == 16 && layout.equalizerRows == 9);
    CHECK(layout.popupLines == 5);
    LayoutModel ignored;
    CHECK(!LayoutModel::parse("{", ignored));
}

void testPower(const LayoutModel& layout) {
    Fixture f(layout);
    CHECK(f.vm()["lcd"]["top"] == "CD PLAYER" && f.vm()["lcd"]["bottom"] == "READY");
    CHECK(f.enabled("tuner") && f.enabled("usb") && f.enabled("cd"));   // sélecteur d'appareil actif en veille (§E1)
    CHECK(!f.enabled("play") && f.enabled("power"));
    f.click("play");
    CHECK(f.engine.take().empty());          // éteint : aucun effet

    f.click("power");
    CHECK(f.on("power") && f.enabled("play"));
    f.advance(499);
    CHECK(f.engine.take().empty());
    f.advance(1);
    CHECK(f.engine.take() == "d");           // détection 500 ms après

    f.click("power");                        // extinction
    CHECK(!f.on("power") && !f.enabled("next"));
    CHECK(f.vm()["powerOffCountdownMs"] == 5000);
    CHECK(!f.vm()["cover"]["visible"]);
    f.input(Type::PointerDown, "lcd_top");   // toucher rallume, sans 'd'
    CHECK(f.on("power") && f.enabled("next"));
    f.advance(1000);
    CHECK(f.engine.take().empty());

    f.click("power");
    f.advance(5000);
    f.input(Type::PointerDown, "lcd_top");   // compte à rebours terminé
    CHECK(!f.on("power"));
}

void testButtons(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    f.input(Type::PointerDown, "next");
    CHECK(f.engine.take() == "n");           // commande dès l'appui
    CHECK(!f.on("next"));
    f.advance(100);
    f.input(Type::PointerUp, "next");
    CHECK(f.on("next"));
    f.advance(199);
    CHECK(f.on("next"));
    f.advance(1);
    CHECK(!f.on("next"));                    // flash bref : auto-off après 200 ms

    f.click("play");
    CHECK(f.engine.take() == "p");
    CHECK(!f.on("play"));                    // l'état vient du moteur
    // D19 : la réponse du moteur arrive avant le relâchement
    f.input(Type::PointerDown, "play");
    f.event(make(PlayerEvent::PLAY_STATE_CHANGED, 1, true));
    f.advance(100);
    f.input(Type::PointerUp, "play");
    CHECK(f.on("play"));
    f.event(make(PlayerEvent::PLAY_STATE_CHANGED, 0, false));
    CHECK(!f.on("play"));                    // réconcilié avec le moteur
    f.engine.take();

    // La piste affichée suit celle que le moteur annonce à la lecture
    f.event(make(PlayerEvent::TRACK_CHANGED, 3));
    CHECK(f.vm()["lcd"].dump().find("3/") != std::string::npos);
    f.event(make(PlayerEvent::PLAY_STATE_CHANGED, 0, false));   // stop
    f.event(make(PlayerEvent::PLAY_STATE_CHANGED, 1, true));    // lecture
    CHECK(f.vm()["lcd"].dump().find("1/") != std::string::npos);
    CHECK(f.vm()["lcd"].dump().find("3/") == std::string::npos);
    f.event(make(PlayerEvent::PLAY_STATE_CHANGED, 0, false));

    f.input(Type::PointerDown, "stop");
    f.advance(3500);
    f.input(Type::PointerUp, "stop");
    CHECK(!f.on("stop"));                    // appui trop long : pas d'impulsion
}

void testBluetoothOutput(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    f.click("bluetooth");
    CHECK(f.engine.take() == "O");
    CHECK(!f.on("bluetooth"));
    CHECK(f.vm()["popups"]["bt"]["visible"] && f.vm()["popups"]["bt"]["mode"] == "loading");
    CHECK(f.vm()["lcd"]["hidden"]);

    PlayerEvent list = make(PlayerEvent::BLUETOOTH_DEVICE_LIST);
    list.bluetoothDevices = {{"JBL", "AA", false, false},
                             {"Casque", "BB", true, false},
                             {"Enceinte \xC3\xA9t\xC3\xA9", "CC", true, true}};
    f.preferred = "BB";
    f.event(list);
    auto bt = f.vm()["popups"]["bt"];
    CHECK(bt["mode"] == "list" && bt["items"].size() == 4);
    CHECK(bt["selected"] == 1);
    CHECK(bt["items"][2]["label"] == "Enceinte ete");
    CHECK(bt["items"][3]["label"] == "Annuler");

    f.input(Type::BtSelect, "", 2);          // garde de 250 ms
    CHECK(f.engine.selections.empty());
    f.input(Type::BtScroll, "", 10);
    CHECK(f.vm()["popups"]["bt"]["selected"] == 3);
    f.advance(300);
    f.input(Type::BtSelect, "", 2);          // D17 : 3e appareil
    CHECK(f.engine.selections == std::vector<int>{2});
    CHECK(f.engine.take().empty());
    CHECK(f.vm()["popups"]["bt"]["mode"] == "loading" && f.on("bluetooth"));

    PlayerEvent connected = make(PlayerEvent::BLUETOOTH_CONNECTED, 2, true, "CC");
    f.event(connected);
    CHECK(!f.vm()["popups"]["bt"]["visible"] && f.on("bluetooth"));
    CHECK(!f.vm()["lcd"]["hidden"]);

    // Annulation
    f.event(make(PlayerEvent::BLUETOOTH_DISCONNECTED));
    f.click("bluetooth");
    f.engine.take();
    f.event(list);
    f.advance(300);
    f.input(Type::BtSelect, "", 3);
    CHECK(f.engine.take() == "X");
    CHECK(!f.vm()["popups"]["bt"]["visible"] && !f.on("bluetooth"));

    // Sans réponse : la popup se ferme après 30 s
    f.click("bluetooth");
    f.advance(30000);
    CHECK(!f.vm()["popups"]["bt"]["visible"]);
}

void testBluetoothInput(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    f.input(Type::PointerDown, "bluetooth");
    f.advance(5000);
    CHECK(f.engine.take().empty());          // maintenu : rien, il n'y a plus d'appui long
    f.input(Type::PointerCancel, "bluetooth");
    f.input(Type::PairRemote, "");           // demandé par la fenêtre de configuration
    CHECK(f.engine.take() == "I");
    CHECK(f.vm()["popups"]["pin"]["visible"]);
    CHECK(f.vm()["buttons"]["bluetooth"]["blinking"]);

    // Clignotement (comme l'ancien code : éteint à 450 ms, allumé à 900 ms)
    f.advance(450);
    CHECK(!f.on("bluetooth"));
    f.advance(450);
    CHECK(f.on("bluetooth"));
    f.advance(450);
    CHECK(!f.on("bluetooth"));

    for (const char* key : {"1", "2", "3", "4", "5"}) {
        f.input(Type::PinKey, key);
    }
    f.input(Type::PinKey, "OK");             // 5 chiffres : refusé
    CHECK(f.savedPin.empty() && f.engine.take().empty());
    f.input(Type::PinKey, "6");
    f.input(Type::PinKey, "7");
    f.input(Type::PinKey, "EFF");
    f.input(Type::PinKey, "9");
    CHECK(f.vm()["popups"]["pin"]["digits"] == "123459");
    f.input(Type::PinKey, "OK");
    CHECK(f.savedPin == "123459" && f.engine.take() == "P");
    CHECK(!f.vm()["popups"]["pin"]["visible"]);

    // Second clic pendant l'écoute : arrêt
    f.click("bluetooth");
    CHECK(!f.vm()["buttons"]["bluetooth"]["blinking"] && !f.on("bluetooth"));
    CHECK(f.engine.take().empty());

    // Fin de la fenêtre d'écoute
    f.input(Type::PairRemote, "");
    f.advance(30000);
    CHECK(!f.vm()["buttons"]["bluetooth"]["blinking"]);
    CHECK(!f.vm()["popups"]["pin"]["visible"]);
}

// Entrée « Télécommande infrarouge » : sans capteur détecté, rien ne démarre
void testInfraredFromMenu(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    f.input(Type::LearnIr, "");
    CHECK(f.engine.irStarted == 0);
    f.engine.irSensor = true;
    f.input(Type::LearnIr, "");
    CHECK(f.engine.irStarted == 1);
}

// Entrée « Sortie Bluetooth » de la fenêtre de configuration
void testBluetoothFromMenu(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    f.engine.take();
    f.input(Type::ChooseBluetooth, "");
    CHECK(f.vm()["popups"]["bt"]["visible"]);
    CHECK(!f.engine.take().empty());
}

void testUnavailable(const LayoutModel& layout) {
    Fixture f(layout);
    f.engine.caps = IPlayerEngine::CAP_CD | IPlayerEngine::CAP_AUDIO;
    f.powerOn();
    f.click("bluetooth");
    CHECK(f.engine.take().empty());
    CHECK(f.vm()["lcd"]["bottom"] == "BLUETOOTH INDISPONIBLE");
    CHECK(f.vm()["lcd"]["message"]);
    f.advance(3000);
    CHECK(f.vm()["lcd"]["bottom"] != "BLUETOOTH INDISPONIBLE");

    PlayerEvent failed = make(PlayerEvent::IR_LEARNING);
    failed.irLearningStage = 3;
    f.event(failed);
    CHECK(f.vm()["lcd"]["bottom"] == "IR INDISPONIBLE");
}

void testDisc(const LayoutModel& layout) {
    Fixture f(layout);
    f.powerOn();
    PlayerEvent inserted = make(PlayerEvent::CD_INSERTED, 0, true);
    inserted.trackCount = 3;
    inserted.trackDurations = {200, 3000, 400};
    f.event(inserted);
    CHECK(f.vm()["lcd"]["top"] == "3 pistes - 1:00:00");
    CHECK(f.vm()["lcd"]["bottom"] == "UNKNOWN ARTIST - UNKNOWN ALBUM");
    CHECK(f.covers.empty());

    // État de la recherche en ligne
    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_SEARCHING));
    CHECK(f.vm()["lcd"]["bottom"] == "RECHERCHE EN COURS...");
    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_UNREACHABLE));
    CHECK(f.vm()["lcd"]["bottom"] == "SERVEUR LENT, PATIENTEZ...");
    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_UNKNOWN_DISC));
    CHECK(f.vm()["lcd"]["bottom"] == "DISQUE INCONNU");
    // Un autre disque repart sans état
    f.event(inserted);
    CHECK(f.vm()["lcd"]["bottom"] == "UNKNOWN ARTIST - UNKNOWN ALBUM");
    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_SEARCHING));

    PlayerEvent meta = make(PlayerEvent::CD_METADATA, 0, true);
    meta.artist = "Bj\xC3\xB6rk";
    meta.album = "D\xC3\xA9" "but";
    meta.releaseId = "r1";
    meta.trackTitles = {"Un", "Deux"};
    f.event(meta);
    f.event(meta);
    CHECK(f.vm()["lcd"]["bottom"] == "Bjork - Debut");
    CHECK(f.covers == std::vector<std::string>{"r1"});   // une seule demande

    PlayerEvent track = make(PlayerEvent::TRACK_CHANGED, 2);
    track.trackCount = 3;
    track.currentTime = 65;
    f.event(track);
    CHECK(f.vm()["lcd"]["top"] == "2/3 - 1:05/50:00");
    CHECK(f.vm()["lcd"]["bottom"] == "Bjork - Deux");
    track.intValue = 3;
    f.event(track);
    CHECK(f.vm()["lcd"]["bottom"] == "Bjork - Track 3");

    const int clearedBefore = f.coverCleared;   // la mise sous tension efface déjà
    f.event(make(PlayerEvent::CD_EJECTED));
    CHECK(f.vm()["lcd"]["top"] == "NO DISC" && f.vm()["lcd"]["bottom"] == "");
    CHECK(f.coverCleared == clearedBefore + 1);

    // D5 : une erreur non Bluetooth ne touche pas aux popups
    f.click("bluetooth");
    f.event(make(PlayerEvent::PLAYER_ERROR, 0, false, "Lecture impossible"));
    CHECK(f.vm()["popups"]["bt"]["visible"]);
    CHECK(f.vm()["lcd"]["bottom"] == "Lecture impossible");
}

// Interface qui se met à l'écoute après l'ouverture du disque
void testLateInterface(const LayoutModel& layout) {
    cdp::DiscStateReplay state;
    PlayerEvent inserted = make(PlayerEvent::CD_INSERTED, 0, true);
    inserted.trackCount = 2;
    inserted.trackDurations = {60, 60};
    state.record(inserted);
    state.record(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_SEARCHING));

    const auto lcd = [&layout, &state] {
        Fixture f(layout);
        f.powerOn();
        state.replay([&f](const PlayerEvent& event) { f.event(event); });
        return f.vm()["lcd"];
    };
    CHECK(lcd()["top"] == "2 pistes - 2:00");
    CHECK(lcd()["bottom"] == "RECHERCHE EN COURS...");

    PlayerEvent meta = make(PlayerEvent::CD_METADATA, 0, true);
    meta.artist = "A";
    meta.album = "B";
    state.record(meta);
    CHECK(lcd()["top"] == "2 pistes - 2:00");
    CHECK(lcd()["bottom"] == "A - B");

    // Un nouveau disque ne reprend rien du précédent
    state.record(inserted);
    CHECK(lcd()["bottom"] == "UNKNOWN ARTIST - UNKNOWN ALBUM");

    state.record(make(PlayerEvent::CD_EJECTED));
    int replayed = 0;
    state.replay([&replayed](const PlayerEvent&) { ++replayed; });
    CHECK(replayed == 0);
}

// La détection suit l'animation de démarrage, et un échec se voit à l'écran
void testStartupDetection(const LayoutModel& layout) {
    Fixture f(layout);
    f.ui->setDetectDelay(std::chrono::milliseconds(4300));
    f.engine.take();
    f.click("power");
    f.advance(4000);
    CHECK(f.engine.take().empty());
    f.advance(500);
    CHECK(f.engine.take() == "d");

    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_DRIVE_REMOTE));
    CHECK(f.vm()["lcd"]["top"] == "ACCES CD REFUSE");
    CHECK(f.vm()["lcd"]["bottom"] == "SESSION A DISTANCE");
    f.event(make(PlayerEvent::CD_LOOKUP_STATUS, PlayerEvent::LOOKUP_DRIVE_UNREADABLE));
    CHECK(f.vm()["lcd"]["top"] == "CD ILLISIBLE");
    // Le disque finit par s'ouvrir : l'échec disparaît
    PlayerEvent inserted = make(PlayerEvent::CD_INSERTED, 0, true);
    inserted.trackCount = 2;
    inserted.trackDurations = {60, 60};
    f.event(inserted);
    CHECK(f.vm()["lcd"]["top"] == "2 pistes - 2:00");

    // Extinction : mise en veille, sans toucher à l'écran qui s'éteint
    CHECK(f.engine.standbys == 0);
    f.click("power");
    CHECK(f.engine.standbys == 1);
    CHECK(f.vm()["lcd"]["top"] == "2 pistes - 2:00");
    // Rallumage : écran remis à zéro, aucune lecture avant la fin de l'animation
    f.engine.take();
    f.click("power");
    CHECK(f.vm()["lcd"]["top"] == "CD PLAYER" && f.vm()["lcd"]["bottom"] == "READY");
    f.advance(4000);
    CHECK(f.engine.take().empty());
    f.advance(500);
    CHECK(f.engine.take() == "d");

    // Extinction avant la fin de l'animation : la détection est abandonnée
    f.click("power");
    f.engine.take();
    f.click("power");
    f.advance(2000);
    f.click("power");
    f.advance(5000);
    CHECK(f.engine.take().empty());
}

void testMediaWatch() {
    using Watch = cdp::MediaWatch;
    Watch watch;
    CHECK(watch.poll(false, false) == Watch::Action::None);
    CHECK(watch.poll(true, false) == Watch::Action::Load);

    // Ouverture trop tôt : nouvel essai, mais pas sans fin
    int attempts = 1;
    watch.openFailed();
    while (watch.poll(true, false) == Watch::Action::Load) {
        ++attempts;
        watch.openFailed();
    }
    CHECK(attempts == Watch::kMaxOpenAttempts);
    CHECK(watch.poll(false, false) == Watch::Action::None);
    CHECK(watch.poll(true, false) == Watch::Action::Load);

    // Retrait par le bouton du lecteur, puis autre disque
    CHECK(watch.poll(true, true) == Watch::Action::None);
    CHECK(watch.poll(false, true) == Watch::Action::None);   // réponse isolée
    CHECK(watch.poll(true, true) == Watch::Action::None);
    CHECK(watch.poll(false, true) == Watch::Action::None);
    CHECK(watch.poll(false, true) == Watch::Action::Unload);
    CHECK(watch.poll(false, false) == Watch::Action::None);
    CHECK(watch.poll(true, false) == Watch::Action::Load);

    // Éjection logicielle sans effet : le disque n'est pas rechargé aussitôt
    CHECK(watch.poll(true, true) == Watch::Action::None);
    CHECK(watch.poll(true, false) == Watch::Action::None);
}

void testRemoteAndKeys(const LayoutModel& layout) {
    Fixture f(layout);
    PlayerEvent remote = make(PlayerEvent::REMOTE_COMMAND);
    remote.commandChar = 'w';                // D2 : Power de la télécommande
    f.event(remote);
    CHECK(f.on("power"));
    f.advance(500);
    CHECK(f.engine.take() == "d");

    remote.commandChar = 'n';
    f.event(remote);
    CHECK(f.on("next") && f.engine.take().empty());

    remote.commandChar = 'P';                // n'est plus la commande Power
    f.event(remote);
    CHECK(f.on("power"));

    f.input(Type::Key, " ");
    f.input(Type::Key, "MediaTrackPrevious");
    f.input(Type::Key, "E");
    CHECK(f.engine.take() == "pbe");

    f.input(Type::Key, "r");                 // touches de test désactivées
    CHECK(f.engine.irStarted == 0);
    CHECK(!f.ui->quitRequested());
    f.input(Type::Key, "q", 0, true);
    CHECK(f.ui->quitRequested());

    Fixture debug(layout, true);
    debug.input(Type::Key, "r");
    CHECK(debug.engine.irStarted == 1);
    debug.input(Type::Key, "m");
    CHECK(debug.vm()["popups"]["bt"]["visible"]);
    debug.input(Type::Key, "l");
    CHECK(debug.vm()["lcd"]["hidden"]);
}

void testIr(const LayoutModel& layout) {
    Fixture f(layout);
    PlayerEvent ir = make(PlayerEvent::IR_LEARNING);
    ir.irLearningStage = 0;
    ir.irButtonName = "Stop";
    ir.irStepIndex = 1;
    ir.irTotalSteps = 9;
    f.event(ir);
    auto popup = f.vm()["popups"]["ir"];
    CHECK(popup["visible"] && popup["question"] == "APPUYEZ SUR : Stop");
    CHECK(popup["progress"] == "ETAPE 1 / 9");
    f.input(Type::IrValidate);               // pas encore terminé
    CHECK(f.engine.irCommitted == 0);
    ir.irLearningStage = 2;
    f.event(ir);
    CHECK(f.vm()["popups"]["ir"]["decision"]);
    f.input(Type::IrValidate);
    CHECK(f.engine.irCommitted == 1 && !f.vm()["popups"]["ir"]["visible"]);

    ir.irLearningStage = 0;
    f.event(ir);
    f.input(Type::IrCancel);
    CHECK(f.engine.irCancelled == 1);

    // D3 : l'entrée IR de la liste Bluetooth démarre l'apprentissage
    f.powerOn();
    f.input(Type::PairRemote, "");
    f.engine.take();
    f.input(Type::Key, "x");
    // la liste n'est acceptée que si la popup de liste est ouverte
    PlayerEvent list = make(PlayerEvent::BLUETOOTH_DEVICE_LIST);
    f.event(list);
    CHECK(!f.vm()["popups"]["bt"]["visible"]);
}

void testIrEntry(const LayoutModel& layout) {
    Fixture f(layout, true);
    f.powerOn();
    f.input(Type::PairRemote, "");
    f.input(Type::Key, "m");                 // ouvre la popup de liste pendant l'écoute
    f.engine.take();
    f.event(make(PlayerEvent::BLUETOOTH_DEVICE_LIST));
    CHECK(f.vm()["popups"]["bt"]["items"].size() == 2);
    f.advance(300);
    f.input(Type::BtSelect, "", 0);
    CHECK(f.engine.irStarted == 1);
    CHECK(f.engine.selections.empty() && f.engine.take().empty());
}

} // namespace

// Volume et muet du lecteur : curseur, molette, touche, clavier, télécommande
void testVolume(const LayoutModel& layout) {
    CHECK(layout.button("mute") && !layout.button("mute")->momentary);
    Fixture f(layout);
    CHECK(f.vm()["volume"]["value"] == 50 && !f.vm()["volume"]["muted"]);
    CHECK(!f.vm()["volume"]["enabled"]);
    f.input(Type::Volume, "", 40);
    CHECK(f.engine.vol == 50);                       // en veille, sans effet

    f.powerOn();
    CHECK(f.vm()["volume"]["enabled"] && f.enabled("mute"));
    f.input(Type::Volume, "", 40);
    CHECK(f.engine.vol == 40 && f.vm()["volume"]["value"] == 40);
    CHECK(f.vm()["lcd"]["message"] && f.vm()["lcd"]["bottom"] == "VOLUME 40");
    f.input(Type::VolumeStep, "", 2);
    CHECK(f.engine.vol == 42);
    f.input(Type::VolumeStep, "", -200);
    CHECK(f.engine.vol == 0);                        // borné
    f.input(Type::Volume, "", 250);
    CHECK(f.engine.vol == 100);

    // Muet : touche, puis un nouveau réglage le lève
    f.click("mute");
    CHECK(f.engine.muted && f.vm()["volume"]["muted"] && f.on("mute"));
    CHECK(f.vm()["lcd"]["bottom"] == "MUET");
    CHECK(f.engine.vol == 100);                      // le volume est conservé (réglé à 100 plus haut)
    f.input(Type::Volume, "", 70);
    CHECK(!f.engine.muted && !f.on("mute"));
    f.click("mute");
    f.click("mute");
    CHECK(!f.engine.muted);

    // Clavier
    f.input(Type::Key, "-");
    CHECK(f.engine.vol == 65);
    f.input(Type::Key, "+");
    f.input(Type::Key, "+");
    CHECK(f.engine.vol == 75);
    f.input(Type::Key, "m");
    CHECK(f.engine.muted);
    f.input(Type::Key, "m");
    CHECK(!f.engine.muted);

    // Télécommande : le moteur prévient l'interface
    f.event(make(PlayerEvent::VOLUME_CHANGED, 30, true));
    CHECK(f.vm()["volume"]["value"] == 30 && f.vm()["volume"]["muted"] && f.on("mute"));
    f.event(make(PlayerEvent::VOLUME_CHANGED, 55, false));
    CHECK(f.vm()["volume"]["value"] == 55 && !f.on("mute"));

    // Extinction : le curseur se fige, le réglage reste
    f.click("power");
    f.advance(100);
    CHECK(!f.vm()["volume"]["enabled"] && f.vm()["volume"]["value"] == 55);
    f.input(Type::Volume, "", 5);
    CHECK(f.engine.vol != 5);
}

// Geste du curseur de volume de la page 2D : mêmes règles qu'en 3D
void testSliderGesture(const LayoutModel& layout) {
    const SliderGeometry& g = layout.slider;
    CHECK(g.present && g.zoneX == 926 && g.grooveH == 76 && g.muteY == 435);
    VolumeGesture gesture(g);
    std::vector<UiInput> out;

    // Appui tout en haut de la rainure : 10 au plus
    gesture.down(g.grooveCenterX(), g.grooveY, 50, true, out);
    CHECK(out.size() == 1 && out[0].type == Type::Volume && out[0].index == 60 && gesture.held());
    gesture.release();
    CHECK(!gesture.held());

    // Poignée saisie : rien à l'appui, puis le volume suit le geste, borné
    out.clear();
    const float knob = g.knobCenterY(50);
    gesture.down(g.grooveCenterX(), knob, 50, true, out);
    CHECK(out.empty() && gesture.held());
    gesture.move(knob - g.grooveH * 0.2f, out);
    CHECK(out.size() == 1 && out[0].index == 70);
    gesture.move(knob - g.grooveH * 0.2f, out);
    CHECK(out.size() == 1);                              // pas de répétition
    gesture.move(knob - 500, out);
    CHECK(out.back().index == 100);
    gesture.move(knob + 500, out);
    CHECK(out.back().index == 0);
    gesture.release();
    gesture.move(knob, out);
    CHECK(out.back().index == 0);                        // relâché : plus de suivi

    // Molette : vers le haut, le volume monte de 2 ; sur la touche muet aussi
    out.clear();
    gesture.wheel(g.zoneX + 5, g.zoneY + 5, -1, true, out);
    gesture.wheel(g.muteX + 5, g.muteY + 5, 1, true, out);
    CHECK(out.size() == 2 && out[0].type == Type::VolumeStep && out[0].index == 2 &&
          out[1].index == -2);

    // Veille et hors zone : sans effet
    out.clear();
    gesture.down(g.grooveCenterX(), knob, 50, false, out);
    gesture.wheel(g.zoneX + 5, g.zoneY + 5, 1, false, out);
    gesture.down(10, 10, 50, true, out);
    gesture.wheel(10, 10, 1, true, out);
    CHECK(out.empty() && !gesture.held());
}

void testSystemVolume(const LayoutModel& layout) {
    auto system = std::make_shared<FakeSystemVolume>();
    Fixture f(layout, false, system);
    f.powerOn();
    // Le curseur reprend le volume de l'appareil, sans le modifier ; gain interne entier
    CHECK(f.vm()["volume"]["value"] == 30 && system->current.level == 30);
    CHECK(f.engine.vol == 100);
    f.input(Type::Volume, "", 70);
    CHECK(system->current.level == 70 && f.engine.vol == 100);
    system->external(55);
    f.advance(16);
    CHECK(f.vm()["volume"]["value"] == 55);
    // Télécommande : le moteur transmet le pas
    PlayerEvent remote = make(PlayerEvent::VOLUME_CHANGED, 95, false);
    remote.volumeStep = -5;
    f.event(remote);
    CHECK(system->current.level == 50 && f.vm()["volume"]["value"] == 50 && f.engine.vol == 100);
}

// Contrat des styles, sur la vue réelle du lecteur
void testStyleContract(const LayoutModel& layout) {
    Fixture f(layout);
    CHECK(f.ui->disc().trackCount == 0);
    f.powerOn();
    PlayerEvent inserted = make(PlayerEvent::CD_INSERTED, 0, true);
    inserted.trackCount = 3;
    inserted.trackDurations = {200, 300, 400};
    f.event(inserted);
    PlayerEvent playing = make(PlayerEvent::PLAY_STATE_CHANGED, 2, true);
    playing.currentTime = 75;
    f.event(playing);

    const cdpstyle::ScreenState state = cdpstyle::cdState(f.vm(), f.ui->disc());
    CHECK(state.text("source") == "cd" && state.text("etat") == "lecture");
    CHECK(state.number("numero") == 2 && state.number("total") == 3);
    CHECK(state.text("temps") == "1:15" && state.text("duree") == "5:00" && state.text("reste") == "-3:45");
    CHECK(state.number("progression") == 0.25);
    CHECK(!state.has("principal") && !state.has("titre"));      // disque inconnu : rien d'inventé
    CHECK(state.list.size() == 3 && state.list[1].current && state.list[2].detail == "6:40");
    CHECK(state.command("lecture").available && state.command("aleatoire").available);
    CHECK(!state.command("aleatoire").active && !state.command("repetition").active);

    // Une commande du contrat agit comme la touche
    for (const UiInput& input : cdpstyle::cdInputs({"suivant"}, state)) {
        f.ui->enqueueInput(input);
    }
    f.ui->tick(f.now);
    CHECK(f.engine.take() == "n");
    CHECK(cdpstyle::cdInputs({"aleatoire"}, state).empty());

    f.click("power");
    CHECK(f.ui->disc().trackCount == 0);
}

int main() {
    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    LayoutModel layout;
    CHECK(LayoutModel::parse(content.str(), layout));
    if (g_testFailures != 0) {
        return TEST_RESULT();
    }

    testLayout(layout);
    testPower(layout);
    testButtons(layout);
    testBluetoothOutput(layout);
    testBluetoothInput(layout);
    testInfraredFromMenu(layout);
    testBluetoothFromMenu(layout);
    testUnavailable(layout);
    testDisc(layout);
    testLateInterface(layout);
    testMediaWatch();
    testStartupDetection(layout);
    testRemoteAndKeys(layout);
    testIr(layout);
    testIrEntry(layout);
    testVolume(layout);
    testSliderGesture(layout);
    testSystemVolume(layout);
    testStyleContract(layout);
    return TEST_RESULT();
}
