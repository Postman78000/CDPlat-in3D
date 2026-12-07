// Logique d'écran du tuner : textes, voyants, connexion différée, mémoires,
// popups, volume, veille et clavier
#include "test_check.h"
#include "fake_system_volume.h"
#include "radio_mock_backend.h"

#include "plugins/common/aac/decoder_help.h"
#include "radio/ui/radio_ui_controller.h"

#include <chrono>
#include <cmath>

using namespace webradio;
using Type = RadioInput::Type;

namespace {

struct Tuner {
    MockRadioBackend backend;
    int switches{0};
    std::string lastTarget;
    std::unique_ptr<RadioUiController> ui;
    RadioUiController::TimePoint now{RadioUiController::TimePoint{} + std::chrono::hours(1)};

    explicit Tuner(const RadioState& stored = {},
                   std::shared_ptr<cdp::ISystemVolume> system = nullptr) {
        backend.stored = stored;
        RadioHooks hooks;
        hooks.systemVolume = std::move(system);
        hooks.switchSource = [this](const std::string& target) {
            ++switches;
            lastTarget = target;
        };
        ui = std::make_unique<RadioUiController>(backend, RadioSettings{"BE"}, hooks);
    }
    void step(int ms = 0) {
        now += std::chrono::milliseconds(ms);
        ui->tick(now);
    }
    void input(Type type, const std::string& text = {}, int index = 0) {
        ui->enqueueInput({type, text, index, false, false});
        step();
    }
    void tap(const std::string& target) {
        input(Type::PointerDown, target);
        step(50);
        input(Type::PointerUp, target);
    }
    void key(const std::string& name, bool shift = false, bool ctrl = false) {
        ui->enqueueInput({Type::Key, name, 0, ctrl, shift});
        step();
    }
    void loadBand(int count = 64, const std::string& country = "BE") {
        backend.event(RadioEvent::Type::BandLoaded);
        backend.pending.back().band = mockBand(country, count);
        backend.pending.back().source = Source::Network;
        step();
    }
    void powerUp() {
        tap("power");
        loadBand();
        step(1600);
        backend.calls.clear();
    }
    RadioView view() { return ui->view(); }
};

void testPowerAndStandby() {
    Tuner t;
    CHECK(!t.view().power && t.view().station.empty());
    CHECK(t.view().button("power").enabled && !t.view().button("next").enabled);
    // En veille, seuls la marche, les boutons de choix d'appareil et Ctrl+Q répondent
    t.tap("next");
    t.key(" ");
    t.input(Type::VolumeDelta, "volume", 5);
    CHECK(t.switches == 0 && t.view().volume == 50);
    t.tap("cd");
    t.tap("usb");
    CHECK(t.switches == 2);
    t.switches = 0;
    CHECK(t.backend.count("play") == 0 && t.backend.count("bande") == 0);
    t.key("q", false, true);
    CHECK(t.ui->quitRequested());

    t.tap("power");
    RadioView v = t.view();
    CHECK(v.power && v.splash && v.station == "INTERNET RADIO" && v.title == "PR\xC3\x8AT");
    CHECK(v.message == "CHARGEMENT...");
    CHECK(v.country == "BE");   // pays de prédilection au premier lancement
    CHECK(t.backend.count("bande BE") == 1);
    t.loadBand();
    t.step(1600);
    v = t.view();
    CHECK(!v.splash && v.station == "Station 0" && v.message.empty());
    CHECK(v.position == "1/64" && v.title == "JAZZ \xC2\xB7 SOUL \xC2\xB7 GROOVE");
    CHECK(v.format == "MP3 128 kbps" && v.state == StreamState::Stopped);
    CHECK(t.backend.count("play") == 0);   // rien à reprendre
    t.tap("power");
    CHECK(!t.view().power && t.backend.calls.back() == "stop");
}

void testResume() {
    RadioState stored;
    stored.lastStation = mockStation(5);
    stored.volume = 10;
    stored.activeCountry = "CH";
    Tuner t(stored);
    CHECK(t.backend.calls[0] == "volume 10");
    t.tap("power");
    CHECK(t.backend.count("bande CH") == 1 && t.backend.count("play") == 0);
    t.step(1600);
    CHECK(t.backend.count("play s5") == 1);   // après l'écran d'accueil
    CHECK(t.view().state == StreamState::Connecting);

    RadioState manual = stored;
    manual.autoResume = false;
    Tuner quiet(manual);
    quiet.tap("power");
    quiet.step(1600);
    CHECK(quiet.backend.count("play") == 0 && quiet.view().station == "Station 5");
}

void testPlaybackAndDisplay() {
    Tuner t;
    t.powerUp();
    t.tap("play");
    CHECK(t.backend.calls.back() == "play s0");
    CHECK(t.view().stateText == "CONNEXION...");
    t.backend.state(StreamState::Buffering);
    t.step();
    CHECK(t.view().stateText == "MISE EN TAMPON" && t.view().button("play").on);

    t.backend.state(StreamState::Live);
    t.backend.event(RadioEvent::Type::StreamInfo);
    t.backend.pending.back().info = {"MP3", 320, 44100, 2, false};
    t.backend.title("Miles Davis - So What");
    t.backend.event(RadioEvent::Type::Network);
    t.backend.pending.back().network = {LinkType::Wifi, 80};
    t.backend.current.state = StreamState::Live;
    t.backend.current.bufferPercent = 72;
    t.backend.current.bufferSeconds = 5;
    t.backend.current.rateRatio = 1;
    t.backend.current.listenSeconds = 167;
    t.step(10);
    RadioView v = t.view();
    CHECK(v.stateText == "EN DIRECT" && v.title == "Miles Davis \xE2\x80\x93 So What");
    CHECK(v.format == "MP3 320 kbps" && v.hd && v.stereo && v.bufferPercent == 72);
    CHECK(v.details == "44,1 kHz \xC2\xB7 ST\xC3\x89R\xC3\x89O \xC2\xB7 02:47");
    CHECK(v.streamLed && v.wifiLed && v.networkBars == 4 && v.quality > 0.99);
    t.backend.current.listenSeconds = 3725;
    t.step();
    CHECK(t.view().details.find("1:02:05") != std::string::npos);

    t.tap("play");   // pause : reprise en direct ensuite
    CHECK(t.backend.calls.back() == "pause" && t.view().stateText == "PAUSE");
    t.tap("play");
    CHECK(t.backend.calls.back() == "play s0");
    t.tap("stop");
    CHECK(t.backend.calls.back() == "stop" && t.view().stateText == "ARR\xC3\x8AT");
    CHECK(!t.view().streamLed);

    // Voyant FLUX clignotant à 2 Hz pendant la connexion
    t.tap("play");
    int lit = 0, dark = 0;
    for (int i = 0; i < 20; ++i) {
        t.step(50);
        (t.view().streamLed ? lit : dark) += 1;
    }
    CHECK(lit >= 8 && dark >= 8);

    // Échec : un appui sur lecture réessaie au lieu de mettre en pause
    t.backend.state(StreamState::Error);
    t.step();
    CHECK(t.view().stateText == "STATION INJOIGNABLE");
    const int plays = t.backend.count("play");
    t.tap("play");
    CHECK(t.backend.count("play") == plays + 1);
}

void testPresetThumbnails() {
    // Chaque mémoire garde le logo de SA station (et non celui de la station en cours)
    RadioState stored;
    stored.presets[0] = mockStation(1);
    stored.presets[3] = mockStation(4);
    Tuner s(stored);
    s.step(100);
    const std::vector<std::string> asked = s.backend.thumbnails;
    CHECK(!asked.empty());
    for (const std::string& uuid : asked) {
        webradio::RadioEvent e;
        e.type = webradio::RadioEvent::Type::LogoLoaded;
        e.text = uuid;
        e.data = "IMG-" + uuid;
        s.backend.pending.push_back(e);
    }
    s.step(100);
    const webradio::RadioView view = s.view();
    int checked = 0;
    for (const webradio::PresetView& preset : view.presets) {
        if (!preset.filled) {
            CHECK(!preset.logo);
            continue;
        }
        CHECK(preset.logo && *preset.logo == "IMG-" + preset.uuid);
        ++checked;
    }
    CHECK(checked > 0);
    s.step(100);
    CHECK(s.backend.thumbnails.size() == asked.size());   // une seule demande par station
}

void testNeedles() {
    Tuner t;
    t.powerUp();
    t.backend.vu = {0.0, -5.0};
    t.step(500);
    CHECK(t.view().vuLeftDb == -20);   // à l'arrêt, butée
    t.tap("play");
    for (int i = 0; i < 60; ++i) {
        t.step(16);
    }
    CHECK(std::abs(t.view().vuLeftDb) < 0.2 && std::abs(t.view().vuRightDb + 5) < 0.3);
    t.tap("power");   // en veille, elles retombent avec leur inertie
    t.step(16);
    CHECK(t.view().vuLeftDb > -10);
    for (int i = 0; i < 60; ++i) {
        t.step(16);
    }
    CHECK(t.view().vuLeftDb == -20);
}

void testDial() {
    Tuner t;
    t.powerUp();
    t.step(16);
    CHECK(t.view().dialPosition == 0);
    t.tap("previous");   // dernière station : l'aiguille glisse vers la droite
    t.step(16);
    const double moving = t.view().dialPosition;
    CHECK(moving > 0 && moving < 1);
    for (int i = 0; i < 60; ++i) {
        t.step(16);
    }
    CHECK(t.view().dialPosition == 1);
    t.tap("power");
    t.step(500);
    CHECK(t.view().dialPosition == 1);   // immobile en veille
}

void testStationChange() {
    Tuner t;
    t.powerUp();
    // À l'arrêt : sélection sans lecture, bouclage aux extrémités
    t.tap("previous");
    CHECK(t.view().station == "Station 63" && t.view().position == "64/64");
    t.tap("next");
    CHECK(t.view().station == "Station 0");
    t.step(1000);
    CHECK(t.backend.count("play") == 0);

    t.tap("play");
    t.backend.calls.clear();
    for (int i = 0; i < 3; ++i) {
        t.tap("next");
        t.step(200);
    }
    CHECK(t.view().station == "Station 3");    // le nom s'affiche aussitôt
    CHECK(t.backend.count("play") == 0);       // connexion différée
    t.step(300);
    CHECK(t.backend.count("play") == 0);
    t.step(200);
    CHECK(t.backend.count("play") == 1 && t.backend.calls.back() == "play s3");

    // Un cran du bouton STATION vaut un appui sur suivant ou précédent
    Tuner knob;
    knob.powerUp();
    Tuner keys;
    keys.powerUp();
    for (Tuner* tuner : {&knob, &keys}) {
        tuner->tap("play");
        tuner->step(2000);
    }
    knob.input(Type::StationSteps, "station", 1);
    knob.step(1200);
    knob.input(Type::StationSteps, "station", 1);
    knob.step(1200);
    knob.input(Type::StationSteps, "station", -1);
    knob.step(1200);
    keys.tap("next");
    keys.step(1200);
    keys.tap("next");
    keys.step(1200);
    keys.tap("previous");
    keys.step(1200);
    CHECK(knob.backend.commands() == keys.backend.commands());
    CHECK(knob.view().station == keys.view().station);

    // Rotation rapide : à partir de 6 crans par seconde, pas de 4 stations
    Tuner fast;
    fast.powerUp();
    for (int i = 0; i < 8; ++i) {
        fast.input(Type::StationSteps, "station", 1);
        fast.step(100);
    }
    CHECK(fast.view().station == "Station 17");   // 5 pas de 1, puis 3 pas de 4
}

void testPresets() {
    Tuner t;
    t.powerUp();
    t.tap("preset3");
    CHECK(t.view().message == "M\xC3\x89MOIRE 3 VIDE");
    t.step(2100);
    CHECK(t.view().message.empty());

    // Appui long de 2 s : mémorise, sans rappel au relâchement
    t.input(Type::PointerDown, "preset3");
    t.step(1000);
    CHECK(t.view().presets[2].longPress > 0.49 && t.view().presets[2].longPress < 0.51);
    CHECK(!t.view().presets[2].filled);
    t.step(1100);
    RadioView v = t.view();
    CHECK(v.presets[2].filled && v.presets[2].active && v.presets[2].genre == "JAZZ");
    CHECK(v.presets[2].longPress == 0 && v.recordLed);
    CHECK(v.message == "P3 \xE2\x86\x90 STATION 0" && v.position == "P3");
    CHECK(v.presets[0].genre == "\xE2\x80\x94");
    CHECK(t.backend.saved.presetOf("s0") == 2);   // enregistrée aussitôt
    t.input(Type::PointerUp, "preset3");
    CHECK(t.backend.count("play") == 0);
    t.step(1100);
    CHECK(!t.view().recordLed);

    // Écrasement d'une mémoire occupée
    t.tap("next");
    t.input(Type::PointerDown, "preset3");
    t.step(2100);
    t.input(Type::PointerUp, "preset3");
    CHECK(t.backend.saved.presets[2]->uuid == "s1");

    // Rappel : lecture immédiate quel que soit l'état
    t.tap("next");
    t.tap("preset3");
    CHECK(t.backend.calls.back() == "play s1" && t.view().position == "P3");
    // Maj + chiffre mémorise, le chiffre seul rappelle
    t.key("8", true);
    CHECK(t.view().presets[7].filled);
    t.key("8");
    CHECK(t.backend.calls.back() == "play s1");

    // Un appui relâché ailleurs ne fait rien
    const size_t calls = t.backend.calls.size();
    t.input(Type::PointerDown, "next");
    t.input(Type::PointerUp, "previous");
    t.input(Type::PointerDown, "preset1");
    t.input(Type::PointerCancel);
    t.step(2500);
    CHECK(t.backend.calls.size() == calls && !t.view().presets[0].filled);

    // Aucune station choisie
    Tuner empty;
    empty.tap("power");
    empty.step(1600);
    empty.key("1", true);
    CHECK(empty.view().message == "AUCUNE STATION");
}

void testCountries() {
    Tuner t;
    t.powerUp();
    t.tap("country");
    CHECK(t.view().countries.visible && t.view().countries.loading);
    CHECK(t.backend.count("pays") == 1);
    t.backend.event(RadioEvent::Type::CountriesLoaded);
    t.backend.pending.back().countries = {{"BE", "", 40}, {"CH", "", 30}, {"EC", "", 5},
                                          {"DE", "", 90}, {"ES", "", 8}, {"EG", "", 2},
                                          {"FR", "", 1234}, {"US", "", 5000}, {"GB", "", 900}};
    t.backend.pending.back().source = Source::Network;
    t.step();
    RadioView v = t.view();
    CHECK(!v.countries.loading && v.countries.items.size() == 9);
    const char* const expected[] = {"FR", "US", "GB", "DE", "BE", "EG", "EC", "ES", "CH"};
    // Allemagne, Belgique, Égypte, Équateur, Espagne, Suisse
    for (int i = 0; i < 9; ++i) {
        CHECK(v.countries.items[i].code == expected[i]);
    }
    CHECK(v.countries.selected == 4 && v.countries.items[4].preferred);
    CHECK(formatCount(v.countries.items[0].stationCount) == "1 234");

    t.input(Type::StationSteps, "station", 1);
    CHECK(t.view().countries.selected == 5);
    t.step(1100);
    t.tap("previous");
    CHECK(t.view().countries.selected == 4);
    t.input(Type::ListScroll, {}, -99);
    CHECK(t.view().countries.selected == 0);
    t.key("e");   // premier pays en E : Égypte
    CHECK(t.view().countries.selected == 5);
    t.key("s");   // Suisse, hors des trois premiers
    CHECK(t.view().countries.selected == 8);
    t.key("z");
    CHECK(t.view().countries.selected == 8);
    // Les autres touches sont sans effet sous la popup
    const size_t calls = t.backend.calls.size();
    t.tap("preset1");
    t.tap("mute");
    t.input(Type::VolumeDelta, "volume", 5);
    CHECK(t.backend.calls.size() == calls);
    t.tap("country");   // annule
    CHECK(!t.view().countries.visible && t.view().country == "BE");

    t.tap("play");
    t.tap("country");
    CHECK(!t.view().countries.loading);   // liste déjà connue
    t.input(Type::ListSelect, {}, 8);
    v = t.view();
    CHECK(!v.countries.visible && v.country == "CH" && v.message == "CHARGEMENT...");
    CHECK(t.backend.count("bande CH") == 1);
    CHECK(t.backend.count("stop") == 0);   // la lecture continue
    CHECK(v.station == "Station 0");
    t.loadBand(10, "BE");   // réponse d'un ancien pays : ignorée
    CHECK(t.view().message == "CHARGEMENT...");
    t.loadBand(10, "CH");
    CHECK(t.view().message.empty() && t.view().bandSize == 10);
    t.step(500);
    CHECK(t.backend.saved.activeCountry == "CH");

    t.key("p");
    t.key("Escape");
    CHECK(!t.view().countries.visible);
}

void testVolumeMuteAndSwitch() {
    Tuner t;
    t.powerUp();
    t.input(Type::VolumeDelta, "volume", 5);
    CHECK(t.view().volume == 55 && t.view().volumeMessage == "VOLUME 55");
    CHECK(t.backend.calls.back() == "volume 55");
    t.step(2100);
    CHECK(t.view().volumeMessage.empty());
    t.input(Type::VolumeDelta, "volume", 500);
    CHECK(t.view().volume == 100);
    t.key("-");
    t.key("-");
    t.key("+");
    CHECK(t.view().volume == 98);

    t.tap("mute");
    CHECK(t.view().muted && t.view().button("mute").on && t.view().volume == 98);
    CHECK(t.backend.calls.back() == "muet");
    t.key("-");   // un changement de volume rétablit le son
    CHECK(!t.view().muted);
    t.key("m");
    t.key("m");
    CHECK(!t.view().muted);

    t.tap("cd");
    t.key("Tab", false, true);
    CHECK(t.switches == 2);
    t.tap("power");
    t.tap("cd");        // en veille, le choix d'appareil reste actif (cahier §E1)
    CHECK(t.switches == 3);
    CHECK(t.backend.saved.volume == 96);
}

void testDecoderPopupAndOffline() {
    Tuner t;
    t.powerUp();
    for (int round = 0; round < 2; ++round) {
        t.tap("play");
        t.backend.state(StreamState::NoDecoder);
        t.backend.event(RadioEvent::Type::DecoderMissing);
        t.backend.pending.back().lines = {"DECODEUR", "installez"};
        t.step();
        CHECK(t.view().stateText == "D\xC3\x89" "CODEUR AAC ABSENT");
        CHECK(t.view().decoder.visible == (round == 0));   // une fois par session
        if (round == 0) {
            t.tap("next");   // sans effet sous la popup
            CHECK(t.view().station == "Station 0");
            t.tap("ok");
            CHECK(!t.view().decoder.visible);
        }
    }
    t.tap("next");
    CHECK(t.view().station == "Station 1");

    Tuner offline;
    offline.tap("power");
    offline.backend.event(RadioEvent::Type::BandLoaded);
    offline.backend.pending.back().band.country = "BE";
    offline.step(1600);
    CHECK(offline.view().message == "HORS LIGNE" && offline.view().bandSize == 0);
    offline.tap("next");
    offline.tap("play");
    CHECK(offline.backend.count("play") == 0);

    cdpaac::SystemInfo windows;
    windows.windows = true;
    CHECK(cdpaac::decoderHelp(windows, "").size() >= 6);
    windows.windowsN = true;
    CHECK(cdpaac::decoderHelp(windows, "")[1].find("Media Feature Pack") != std::string::npos);
    const cdpaac::SystemInfo debian = cdpaac::parseOsRelease("ID=raspbian\nID_LIKE=\"debian\"\n");
    CHECK(cdpaac::decoderHelp(debian, "{}")[2] == "sudo apt install ffmpeg");
    CHECK(cdpaac::decoderHelp(cdpaac::parseOsRelease("ID=fedora\n"), "")[2] == "sudo dnf install ffmpeg-free");
    CHECK(cdpaac::decoderHelp(cdpaac::parseOsRelease("ID=gentoo\n"), "")[1].find("GStreamer") ==
          std::string::npos);
    CHECK(cdpaac::decoderHelp(debian, R"({"debian":["autre texte"]})")[1] == "autre texte");
    CHECK(offline.view().toJson()["bandSize"] == 0);
}

// Recherche : saisie sur le clavier de l'écran, filtre sur tout le pays, défilement du résultat
void testSearch() {
    Tuner t;
    t.powerUp();
    CHECK(!t.view().search.visible);
    t.tap("search");
    CHECK(t.view().search.visible && t.view().search.loading);
    CHECK(t.backend.count("tout BE") == 1);
    // Toutes les stations du pays arrivent, triées par nom
    Band all;
    all.country = "BE";
    for (const char* name : {"Radio Contact", "Jazz FM", "Classic 21", "Radio 1", "Rtbf La Une",
                             "Radio Nostalgie", "100% Hits"}) {
        Station s = mockStation(static_cast<int>(all.stations.size()) + 100);
        s.name = name;
        all.stations.push_back(s);
    }
    t.backend.event(RadioEvent::Type::FullListLoaded);
    t.backend.pending.back().band = all;
    t.backend.pending.back().source = Source::Network;
    t.step();
    CHECK(!t.view().search.loading && t.view().search.matchCount == 7);
    // Touches de l'écran : R, A, D
    t.tap("cle:R");
    t.tap("cle:A");
    CHECK(t.view().search.text == "RA" && t.view().search.matchCount == 3);
    t.tap("cle:D");
    CHECK(t.view().search.text == "RAD" && t.view().search.matchCount == 3);
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    CHECK(t.view().search.text.empty() && t.view().search.matchCount == 7);
    // Le clavier physique saisit aussi ; les chiffres comptent
    t.key("r");
    t.key("a");
    t.key("d");
    t.key("i");
    t.key("o");
    t.key(" ");
    t.key("1");
    CHECK(t.view().search.text == "RADIO 1" && t.view().search.matchCount == 1);
    t.key("Backspace");
    t.key("Backspace");
    CHECK(t.view().search.text == "RADIO" && t.view().search.matchCount == 3);
    t.backend.calls.clear();
    t.tap("cle:entree");
    CHECK(!t.view().search.visible);
    CHECK(t.backend.count("play ") == 1);
    RadioView v = t.view();
    CHECK(v.filterText == "RADIO" && v.filterSize == 3);
    const std::string first = v.station;
    // Le sélecteur de radio défile dans le résultat du filtre
    t.input(Type::StationSteps, "station", 1);
    t.step(2000);
    CHECK(t.view().station != first);
    t.tap("next");
    t.step(2000);
    t.tap("next");
    t.step(2000);
    CHECK(t.view().station == first);   // boucle sur 3 résultats
    // Entrée sans saisie : retour à toute la bande
    t.tap("search");
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    t.tap("cle:effacer");
    t.tap("cle:entree");
    CHECK(t.view().filterSize == 0 && !t.view().search.visible);
    // Une saisie sans résultat ne se valide pas
    t.tap("search");
    t.tap("cle:Z");
    t.tap("cle:Z");
    t.tap("cle:entree");
    CHECK(t.view().search.visible && t.view().search.matchCount == 0);
    t.key("Escape");
    CHECK(!t.view().search.visible);
}

} // namespace

void testSystemVolume() {
    auto system = std::make_shared<FakeSystemVolume>();
    RadioState stored;
    stored.volume = 90;
    Tuner t(stored, system);
    t.powerUp();
    // Le volume enregistré ne s'impose pas à l'appareil
    CHECK(t.ui->view().volume == 30 && system->current.level == 30);
    t.input(Type::VolumeDelta, "volume", 4);
    CHECK(system->current.level == 34 && t.ui->view().volume == 34);
    system->external(60);
    t.step(16);
    CHECK(t.ui->view().volume == 60);
}

int main() {
    testPowerAndStandby();
    testResume();
    testPlaybackAndDisplay();
    testPresetThumbnails();
    testNeedles();
    testDial();
    testStationChange();
    testPresets();
    testCountries();
    testVolumeMuteAndSwitch();
    testDecoderPopupAndOffline();
    testSearch();
    testSystemVolume();
    return TEST_RESULT();
}
