// Logique d'écran du lecteur USB : veille, clé, scan, lecture, modes, navigation,
// choix de la source, reprise, volume, erreurs, retrait de clé. Moteur audio sans
// périphérique, vraie bibliothèque de fichiers, sources simulées.
// Exigences couvertes : EF-UI-01 à 06, EF-PLY-01 à 04, EF-PLY-11 à 18, EF-SRC-03, 04, 13,
// EF-VOL-01 à 05, 08, EF-PLY-12 et 13 (reprise, fondu), EF-COV-01, 07, 08, 10 (pochettes en ligne),
// EF-CAR-01, 03 à 06 (carrousel des pochettes)

#include "usb/ui/usb_controller.h"
#include "usb/ui/genre_style.h"
#include "usb/ui/blank_cd.h"
#include "core/platform_env.h"
#include "usb_library_support.h"
#include "usb_io_support.h"
#include "usb_sources_support.h"
#include "usb_test_support.h"
#include "usb_cover_support.h"
#include "fake_system_volume.h"
#include "plugins/common/online/cover_index.h"
#include "plugins/common/online/request_gate.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

using namespace cdpusb;
using namespace usbtest;
using Clock = UsbController::Clock;

namespace {

class FakePicker : public IFolderPicker {
public:
    std::optional<fs::path> pick(const std::string&) override { return result; }
    bool available() const override { return enabled; }
    std::optional<fs::path> result;
    bool enabled{true};
};

struct Fixture {
    TempDir library{"ctl-lib"};
    TempDir state{"ctl-state"};
    std::unique_ptr<Store> store;
    Rig rig;
    FakeWatcher* watcher{nullptr};
    FakeProbe* probe{nullptr};
    std::unique_ptr<SourceManager> sources;
    FakePicker picker;
    std::unique_ptr<UsbController> controller;
    Clock::time_point now{Clock::now()};
    UsbKey keyInfo;

    Fixture(bool populate = true, bool withController = true) : rig(44100, Rig::defaults(), systemAacOrNone()) {
        std::string error;
        store = Store::open(state / "usb.db", error);
        CHECK(store != nullptr);
        if (populate) {
            fill();
        }
        keyInfo = physicalKey("KEY1", "MA CLE", library.path().string());
        auto w = std::make_unique<FakeWatcher>();
        auto p = std::make_unique<FakeProbe>();
        watcher = w.get();
        probe = p.get();
        watcher->present = {keyInfo};
        sources = std::make_unique<SourceManager>(std::move(w), std::move(p), store.get(),
                                                  state / "usb.json", fastSourceOptions());
        sources->start();
        if (withController) {
            make();
        }
    }
    ~Fixture() {
        controller.reset();
        sources->stop();
    }

    static std::unique_ptr<cdpaac::AacDecoderChain> systemAacOrNone() { return noAac(); }

    void fill() {
        Tags t;
        t.artist = "Miles Davis";
        t.album = "Kind of Blue";
        t.year = 1959;
        t.genre = genre;
        const char* const files[] = {"sinus1.flac", "sinus2.flac", "sinus3.flac"};
        for (int i = 0; i < 3; ++i) {
            t.title = "Piste " + std::to_string(i + 1);
            t.track = i + 1;
            CHECK(makeTrack(library.path(), "Miles Davis/Kind of Blue/0" + std::to_string(i + 1) + ".flac", files[i], t));
        }
        Tags a;
        a.artist = "Alice";
        a.album = "Hits";
        a.year = 2001;
        a.genre = genre;
        a.title = "Tube";
        a.track = 1;
        CHECK(makeTrack(library.path(), "Alice/Hits/01.mp3", "sinus1.mp3", a));
        a.title = "Reprise";
        a.track = 2;
        CHECK(makeTrack(library.path(), "Alice/Hits/02.mp3", "sinus2.mp3", a));
    }

    // Pochettes en ligne : réseau remplacé, adresse de contact (EF-COV-10)
    std::shared_ptr<usbtest::FakeHttp> http;
    std::string contact;
    bool contactAsked{true};
    bool askContact{false};                // saisie de l'adresse sur l'écran
    bool localCovers{true};
    std::shared_ptr<FakeSystemVolume> system;
    bool autoEqualizer{false};
    std::string genre;

    void make() {
        UsbServices services;
        services.systemVolume = system;
        services.autoEqualizer = autoEqualizer;
        if (http) {
            services.coverHttp = http;
            services.cover.cacheDir = state / "cache";
            services.cover.version = "9.9";
            services.cover.musicBrainzServer = "http://fake";
            services.cover.coverArtServer = "http://fake-caa";
            services.cover.backoff = {std::chrono::milliseconds(1), std::chrono::milliseconds(1),
                                      std::chrono::milliseconds(1)};
        }
        services.settings.contact = contact;
        services.contactAsked = contactAsked;
        services.askContactOnScreen = askContact;
        services.settings.localCovers = localCovers;
        services.engine = rig.engine.get();
        services.sources = sources.get();
        services.store = store.get();
        services.picker = &picker;
        services.settingsFile = state / "reglages.json";
        UsbHooks hooks;
        hooks.switchTo = [this](const std::string& target) { switched.push_back(target); };
        controller = std::make_unique<UsbController>(services, hooks);
        sources->setPrepareRemoval([this](const UsbKey& k) { controller->prepareRemoval(k); });
    }

    std::vector<std::string> switched;

    const UsbView& view() const { return controller->view(); }

    void tick(int ms = 16) {
        now += std::chrono::milliseconds(ms);
        controller->tick(now);
    }

    // Demande du son comme un périphérique, fait avancer la logique, jusqu'à `condition`
    template <typename Condition>
    bool until(Condition condition, int timeoutMs = 10000) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < end) {
            // Du son demandé comme par un périphérique, 8 fois plus vite que le temps réel :
            // une lecture ne se termine pas pendant que le test attend
            rig.state->pull(0, rig.sound);
            const size_t budget = rig.state->rate * 128 / 1000;
            size_t pulled = 0;
            while (pulled < budget) {
                const size_t available = rig.engine->renderableFrames(std::min<size_t>(1024, budget - pulled));
                if (available == 0) {
                    break;
                }
                rig.state->pull(available, rig.sound);
                pulled += available;
            }
            tick(16);
            if (condition()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        if (condition()) {
            return true;
        }
        const UsbView& v = view();
        std::fprintf(stderr,
                     "  attente vaine : ecran %d, piste %d/%d, « %s » « %s », erreur « %s », volume %d, "
                     "moteur %d, position %.2f\n",
                     static_cast<int>(v.screen), v.number, v.total, v.artist.c_str(), v.title.c_str(),
                     v.errorTitle.c_str(), v.volume, static_cast<int>(rig.engine->status().state),
                     v.position);
        return false;
    }

    void input(UsbInput::Type type, const std::string& text = "", int index = 0, bool ctrl = false) {
        controller->enqueueInput({type, text, index, ctrl, false});
    }
    void press(const std::string& command) {
        input(UsbInput::Type::PointerDown, command);
        tick();
        input(UsbInput::Type::PointerUp, command);
        tick();
    }
    // Appui maintenu `ms` millisecondes, puis relâché
    void hold(const std::string& command, int ms) {
        input(UsbInput::Type::PointerDown, command);
        tick();
        tick(ms);
        input(UsbInput::Type::PointerUp, command);
        tick();
    }
    void key(const std::string& name, bool ctrl = false) {
        input(UsbInput::Type::Key, name, 0, ctrl);
        tick();
    }
    // Clé branchée et lue : écran « arrêt »
    void ready() {
        controller->powerOn();
        watcher->emit(DeviceEvent::Type::Arrived, keyInfo);
        CHECK(until([&] { return view().hasKey && !view().scanning && view().trackCount == 5; }));
        // L'index prêt, le carrousel des pochettes s'affiche de lui-même (issue #25) ; ces essais
        // partent de l'écran d'arrêt
        CHECK(until([&] { return view().screen == Screen::Carousel; }));
        press("stop");
        CHECK(view().screen == Screen::Stopped);
    }
    void play() {
        press("play");
        CHECK(until([&] { return view().screen == Screen::Playing; }));
    }
};

void testPowerAndNoKey() {
    Fixture f;
    CHECK(!f.view().power && f.view().screen == Screen::Standby && f.view().led == LedState::Off);
    // En veille, seule la touche Marche répond
    f.press("play");
    f.press("shuffle");
    CHECK(f.view().screen == Screen::Standby && f.view().shuffle == 0);
    f.press("power");
    CHECK(f.view().power && f.view().screen == Screen::NoKey && f.view().led == LedState::Off);
    CHECK(f.view().buttons.at("power").on);
    // Sans clé, Lecture ouvre le choix de la source
    f.press("play");
    CHECK(f.view().screen == Screen::SourceSelect);
    f.press("stop");
    CHECK(f.view().screen == Screen::NoKey);
    f.press("power");
    CHECK(!f.view().power && f.view().screen == Screen::Standby);
}

void testInsertAndScan() {
    Fixture f;
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);                 // EF-SRC-13 : sans bascule
    CHECK(f.until([&] { return f.view().hasKey; }));
    CHECK(f.view().keyName == "MA CLE" && f.view().keyKind == UsbKey::Kind::Physical);
    // Le scan va à son terme : toutes les pistes, tous les albums
    CHECK(f.until([&] { return !f.view().scanning && f.view().trackCount == 5; }));
    CHECK(f.view().albumCount == 2);
    // Le carrousel des pochettes est proposé dès que l'index est prêt (issue #25)
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel; }));
    CHECK(f.view().carousel.count == 2 && f.view().led == LedState::Steady);
    CHECK(f.view().totalSeconds > 1.0);
    // L'insertion ne lance pas la lecture (EF-PLY-18)
    CHECK(f.rig.engine->status().state == EngineState::Stopped);
    // Une seconde clé branchée : seulement ajoutée à la liste (P5)
    f.watcher->emit(DeviceEvent::Type::Arrived, physicalKey("KEY2", "AUTRE", f.library.path().string()));
    f.tick();
    CHECK(f.view().keyName == "MA CLE");
}

void testInsertWhileStandby() {
    // Une clé branchée quand le lecteur est en veille est là au réveil (EF-SRC-13)
    Fixture f;
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    f.tick();
    CHECK(!f.view().power && f.view().hasKey);
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().trackCount == 5 && !f.view().scanning; }));
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel; }));
}

void testPlayback() {
    Fixture f;
    f.ready();
    f.play();
    CHECK(f.view().number == 1 && f.view().total == 5);
    CHECK(!f.view().title.empty() && !f.view().artist.empty());
    CHECK(f.view().format.find("MP3") == 0);                       // le premier artiste est Alice (MP3)
    CHECK(f.view().buttons.at("play").on);
    // Les artistes sont dans l'ordre d'affichage : Alice avant Miles Davis
    CHECK(f.view().artist == "Alice" && f.view().title == "Tube");
    // Pause, reprise
    f.press("play");
    CHECK(f.until([&] { return f.view().paused; }));
    f.press("play");
    CHECK(f.until([&] { return !f.view().paused; }));
    // Suivant, précédent (avant 3 s : piste précédente)
    f.press("next");
    CHECK(f.until([&] { return f.view().number == 2; }));
    CHECK(f.view().title == "Reprise");
    f.press("previous");
    CHECK(f.until([&] { return f.view().number == 1; }));
    // Stop : arrêt au début de la piste, puis au début de la portée
    f.press("next");
    CHECK(f.until([&] { return f.view().number == 2; }));
    f.press("stop");
    CHECK(f.until([&] { return f.view().screen == Screen::Stopped; }));
    f.press("stop");                                                // second appui : le répertoire de l'album (issue #27)
    CHECK(f.view().screen == Screen::Navigation && f.view().navLevel == "DOSSIERS");
    f.press("play");                                                // la piste sélectionnée est jouée
    CHECK(f.until([&] { return f.view().screen == Screen::Playing; }));
    CHECK(f.view().number == 2);
    // La liste est jouée jusqu'au bout, puis l'arrêt
    CHECK(f.until([&] { return f.view().screen == Screen::Stopped; }, 30000));
}

void testModes() {
    Fixture f;
    f.ready();
    // Les touches de mode font défiler les valeurs et allument leur témoin
    f.press("shuffle");
    CHECK(f.view().shuffle == 1 && f.view().buttons.at("shuffle").on);
    f.press("shuffle");
    CHECK(f.view().shuffle == 2);
    f.press("shuffle");
    CHECK(f.view().shuffle == 0 && !f.view().buttons.at("shuffle").on);
    f.press("repeat");
    CHECK(f.view().repeat == 1 && f.view().buttons.at("repeat").on);
    f.press("repeat");
    CHECK(f.view().repeat == 2);
    f.press("repeat");
    CHECK(f.view().repeat == 0);
    // Changer de mode en cours de lecture ne coupe pas la piste (EF-PLY-16)
    f.play();
    const std::string title = f.view().title;
    f.press("shuffle");
    f.tick(100);
    CHECK(f.view().screen == Screen::Playing && f.view().title == title);
    CHECK(f.view().shuffle == 1);
    f.press("repeat");
    f.press("repeat");                                              // portée
    CHECK(f.view().screen == Screen::Playing && f.view().title == title);
    // Aléatoire : chaque piste est jouée une fois avant la fin
    std::set<std::string> played{f.view().title};
    f.press("repeat");                                              // retour à « arrêtée »
    for (int i = 0; i < 4; ++i) {
        f.press("next");
        const int before = f.view().number;
        CHECK(f.until([&] { return f.view().number != before || f.view().screen != Screen::Playing; }));
        if (f.view().screen == Screen::Playing) {
            played.insert(f.view().artist + f.view().title);
        }
    }
    CHECK(played.size() >= 4);
}

void testRepeatOne() {
    Fixture f;
    f.ready();
    f.press("repeat");                                              // piste
    f.play();
    // La piste se termine et recommence, sans coupure ni passage à la suivante
    const int number = f.view().number;
    f.rig.sound.clear();
    CHECK(f.until([&] { return f.rig.frames() > 44100u * 8; }, 30000));
    CHECK(f.view().screen == Screen::Playing && f.view().number == number);
}

void testNavigation() {
    Fixture f;
    f.ready();
    f.press("navigate:artists");
    CHECK(f.view().screen == Screen::Navigation && f.view().navLevel == "ARTISTES");
    CHECK(f.view().navCount == 3);                                  // TOUTE LA CLE, Alice, Miles Davis
    CHECK(f.view().navEntries[0] == "TOUTE LA CLE");
    f.press("next");
    CHECK(f.view().navEntries[0] == "Alice" && f.view().navPosition == 2);
    f.press("next");
    f.press("next");                                                // bornée
    CHECK(f.view().navEntries[0] == "Miles Davis" && f.view().navPosition == 3);
    // Lecture entre dans le niveau : albums
    f.press("play");
    CHECK(f.view().navLevel == "ALBUMS" && f.view().navEntries[0] == "TOUT L'ARTISTE");
    f.press("next");
    CHECK(f.view().navEntries[0] == "Kind of Blue (1959)");
    f.press("play");
    // L'album choisi : le lecteur se place sur sa première piste, sans démarrer
    CHECK(f.view().screen == Screen::Playing && f.view().paused);
    CHECK(f.view().artist == "Miles Davis" && f.view().number == 1 && f.view().total == 3);
    CHECK(f.rig.engine->status().state == EngineState::Stopped);
    // L'utilisateur choisit sa piste, puis lance la lecture, qui suit la file jusqu'à la dernière
    f.press("next");
    CHECK(f.until([&] { return f.view().number == 2; }));
    CHECK(f.view().title == "Piste 2" && f.rig.engine->status().state == EngineState::Stopped);
    f.press("play");
    CHECK(f.until([&] { return f.rig.engine->status().state == EngineState::Playing; }));
    CHECK(f.view().title == "Piste 2" && f.view().total == 3 && !f.view().paused);

    // Stop remonte d'un niveau, puis quitte
    f.press("navigate:artists");
    CHECK(f.view().screen == Screen::Navigation && f.view().navLevel == "ARTISTES");
    f.press("next");                                                // Alice
    f.press("play");
    CHECK(f.view().navLevel == "ALBUMS");
    f.press("stop");
    CHECK(f.view().navLevel == "ARTISTES" && f.view().navEntries[0] == "Alice");   // sélection retrouvée
    f.press("stop");
    CHECK(f.view().screen == Screen::Playing);

    // Vue Dossiers : l'appui court sur DOSS. ouvre le carrousel, Stop remonte (issue #27)
    f.press("navigate");
    CHECK(f.view().screen == Screen::Carousel && f.view().carousel.items.size() > 0);
    f.press("stop");                                                // ferme le carrousel
    CHECK(f.view().screen == Screen::Playing);
    f.press("stop");                                                // musique en cours : arrêt
    CHECK(f.until([&] { return f.view().screen == Screen::Stopped; }));   // le moteur s'arrête dans son fil
    f.press("stop");                                                // arrêtée : répertoire de l'album
    CHECK(f.view().screen == Screen::Navigation && f.view().navLevel == "DOSSIERS");
    CHECK(f.view().navEntries[0] == "Piste 2");                     // la piste en cours est sélectionnée
    f.press("stop");                                                // un répertoire de moins
    CHECK(f.view().navEntries[0] == "Kind of Blue/");
    f.press("stop");
    CHECK(f.view().navEntries[0] == "Miles Davis/");                // racine : pas de « <parent> »
    f.press("play");                                                // un répertoire : on y entre, sans lire
    CHECK(f.view().screen == Screen::Navigation && f.view().navEntries[0] == "<parent>");
    f.press("stop");
    f.press("stop");
    CHECK(f.view().screen != Screen::Navigation);
}

void testNavigationKeysAndTimeout() {
    Fixture f;
    f.ready();
    f.press("navigate:artists");
    CHECK(f.view().screen == Screen::Navigation);
    // En navigation, les lettres servent à la saisie : « M » ne coupe pas le son (EF-PLY-02)
    f.key("m");
    CHECK(f.view().screen == Screen::Navigation && !f.view().muted);
    CHECK(f.view().navEntries[0] == "Miles Davis" && f.view().navTyped == "M");
    f.key("ArrowUp");
    CHECK(f.view().navEntries[0] == "Alice");
    f.key("ArrowDown");
    CHECK(f.view().navEntries[0] == "Miles Davis");
    f.key("Enter");
    CHECK(f.view().navLevel == "ALBUMS");
    f.key("Backspace");
    CHECK(f.view().navLevel == "ARTISTES");
    f.key("Escape");
    CHECK(f.view().screen == Screen::Stopped);
    // Sans action pendant 8 s, retour à l'écran de lecture (EF-PLY-03)
    f.press("navigate:artists");
    CHECK(f.view().screen == Screen::Navigation);
    f.tick(7000);
    CHECK(f.view().screen == Screen::Navigation);
    f.tick(1100);
    CHECK(f.view().screen == Screen::Stopped);
    // La molette de l'afficheur déplace la sélection
    f.press("navigate:artists");
    f.input(UsbInput::Type::Wheel, "lcd", 1);
    f.tick();
    CHECK(f.view().navEntries[0] == "Alice");
}

void testSourceList() {
    Fixture f;
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().trackCount == 5 && !f.view().scanning; }));
    f.press("source");
    CHECK(f.view().screen == Screen::SourceSelect);
    CHECK(f.view().sources.size() == 2);                            // la clé, puis « + AJOUTER UN DOSSIER... »
    CHECK(f.view().sources[1].add && f.view().sourceSelected == 0);
    // Valider la clé déjà insérée ferme la liste
    f.press("play");
    CHECK(f.view().screen == Screen::Stopped);
    // Stop annule ; sans action pendant 8 s, annulation
    f.press("source");
    f.press("stop");
    CHECK(f.view().screen == Screen::Stopped);
    f.press("source");
    f.tick(8100);
    CHECK(f.view().screen == Screen::Stopped);

    // Ajouter un dossier par le sélecteur natif
    TempDir music("ctl-music");
    CHECK(makeTrack(music.path(), "Zoe/Nouveau/01.flac", "sinus3.flac", Tags{"Nouvelle piste", "Zoe", "Nouveau", "", "", 1, 0, 2020}));
    f.picker.result = music.path();
    std::error_code canonicalError;
    for (const fs::path& form : {music.path(), fs::weakly_canonical(music.path(), canonicalError)}) {
        f.probe->set(cdp::pathToUtf8(form), true);                   // le dossier répond au contrôle
    }
    f.press("source");
    f.press("next");
    CHECK(f.view().sourceSelected == 1);
    f.press("play");
    CHECK(f.until([&] { return f.view().keyName == music.path().filename().string() && f.view().trackCount == 1; }));
    CHECK(f.view().keyKind == UsbKey::Kind::LocalFolder);
    CHECK(f.sources->keys().size() == 2);
    // Et la clé précédente reste dans la liste
    f.press("source");
    CHECK(f.view().sources.size() == 3);
    CHECK(f.view().sourceSelected == 1);                            // la clé en place
    // Sans sélecteur de dossier : message
    f.picker.enabled = false;
    f.press("next");
    f.press("play");
    CHECK(f.view().screen == Screen::Error && f.view().errorTitle == "AUCUN SELECTEUR DE DOSSIER");
}

// Clic sur l'afficheur : la ligne sélectionnée est validée, une ligne suivante est sélectionnée
void testLcdClick() {
    Fixture f;
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().trackCount == 5 && !f.view().scanning; }));
    const auto click = [&](int row) {
        f.input(UsbInput::Type::PointerDown, "lcd");
        f.tick();
        f.input(UsbInput::Type::PointerUp, "lcd", row);
        f.tick();
    };
    f.press("source");
    CHECK(f.view().screen == Screen::SourceSelect && f.view().sourceSelected == 0);
    click(-1);                                                       // hors des lignes : rien
    CHECK(f.view().sourceSelected == 0);
    click(1);                                                        // la ligne « + AJOUTER UN DOSSIER... »
    CHECK(f.view().sourceSelected == 1 && f.view().sources[1].add);
    // Sans sélecteur : le message prouve que la ligne a été validée
    f.picker.enabled = false;
    click(0);
    CHECK(f.view().screen == Screen::Error && f.view().errorTitle == "AUCUN SELECTEUR DE DOSSIER");
    // Avec le sélecteur : le dossier choisi devient une clé
    f.tick(5000);
    TempDir music("ctl-click");
    CHECK(makeTrack(music.path(), "Zoe/Nouveau/01.flac", "sinus3.flac", Tags{"Nouvelle piste", "Zoe", "Nouveau", "", "", 1, 0, 2020}));
    f.picker.enabled = true;
    f.picker.result = music.path();
    std::error_code canonicalError;
    for (const fs::path& form : {music.path(), fs::weakly_canonical(music.path(), canonicalError)}) {
        f.probe->set(cdp::pathToUtf8(form), true);
    }
    f.press("source");
    click(1);
    click(0);
    CHECK(f.until([&] { return f.view().keyName == music.path().filename().string() && f.view().trackCount == 1; }));
    // Navigation (touche DOSS. depuis le carrousel) : un clic sur la ligne sélectionnée y entre,
    // sur une suivante la sélectionne
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel; }));
    f.press("stop");
    f.press("navigate:artists");
    CHECK(f.view().screen == Screen::Navigation);
    CHECK(f.view().navLevel == "ARTISTES");
    click(1);
    CHECK(f.view().navSelected == 1 || f.view().navPosition == 2);
    click(0);
    CHECK(f.view().navLevel == "ALBUMS");
}

void testSwitchKeys() {
    Fixture f;
    f.controller->powerOn();
    f.press("switch:radio");
    f.press("switch:cd");
    CHECK(f.switched == (std::vector<std::string>{"radio", "cd"}));
    f.key("Tab", true);                                              // Ctrl+Tab : appareil suivant
    CHECK(f.switched.back() == "cd");
    CHECK(!f.controller->quitRequested());
    f.key("q", true);
    CHECK(f.controller->quitRequested());
}

void testSystemVolume() {
    Fixture f(true, false);
    f.system = std::make_shared<FakeSystemVolume>();
    f.make();
    f.ready();
    // La reprise de la clé ne modifie pas le volume de l'appareil
    CHECK(f.view().volume == 30 && f.system->current.level == 30);
    CHECK(f.rig.engine->volume() == 100);
    f.input(UsbInput::Type::Volume, "", 45);
    f.tick();
    CHECK(f.system->current.level == 45 && f.rig.engine->volume() == 100);
    f.system->external(70);
    f.tick();
    CHECK(f.view().volume == 70 && f.view().volumeShown);
}

void testAlbumEqualizer() {
    const auto styled = [](const char* genre, const char* style) {
        const int found = eqStyleForGenre(genre);
        return found >= 0 && std::string(cdp::eqStyleId(found)) == style;
    };
    CHECK(styled("Rock", "rock") && styled("Classic Rock", "rock") && styled("Hard Rock", "rock"));
    CHECK(styled("Heavy Metal", "metal") && styled("Hip-Hop/Rap", "hiphop"));
    CHECK(styled("Latin Jazz", "jazz") && styled("Bossa Nova", "jazz"));
    CHECK(styled("Musique classique", "classique") && styled("Op\xC3\xA9ra", "classique"));
    CHECK(styled("\xC3\x89lectro", "electro") && styled("Deep House", "danse"));
    CHECK(styled("Soul", "blues") && styled("Folk", "country") && styled("Chanson franÃ§" "aise", "pop"));
    CHECK(styled("Indie", "rock") && styled("Indie Pop", "pop"));
    CHECK(eqStyleForGenre("") == -1 && eqStyleForGenre("Other") == -1);

    Fixture f(true, false);
    f.autoEqualizer = true;
    f.genre = "Jazz";
    f.fill();
    f.make();
    f.ready();
    f.play();
    int style = -2;
    CHECK(f.until([&] { return cdp::albumCurve(style); }));
    CHECK(style >= 0 && std::string(cdp::eqStyleId(style)) == "jazz");
    // Retouche de l'utilisateur : mémorisée pour l'album
    cdp::EqualizerSettings& eq = cdp::equalizerSettings(cdp::EqDevice::Usb);
    eq.setGain(0, -7.0f);
    cdp::saveEqualizerToDisk(cdp::EqDevice::Usb);
    f.tick();
    f.press("power");
    CHECK(!cdp::albumCurve(style));
    f.press("power");
    CHECK(f.until([&] { return f.view().hasKey && !f.view().scanning; }));
    f.press("stop");
    f.play();
    CHECK(f.until([&] { return cdp::albumCurve(style); }));
    CHECK(style == -1 && eq.gain(0) == -7.0f);
}

void testVolume() {
    Fixture f;
    f.ready();
    CHECK(f.view().volume == 50 && !f.view().volumeShown);
    f.input(UsbInput::Type::Volume, "", 42);
    f.tick();
    CHECK(f.view().volume == 42 && f.view().volumeShown);
    CHECK(f.rig.engine->volume() == 42);
    f.tick(1900);
    CHECK(f.view().volumeShown);
    f.tick(200);
    CHECK(!f.view().volumeShown);                                    // 2 s après le réglage
    // Flèches : pas de 2 ; molette : vers le haut plus fort
    f.key("ArrowUp");
    CHECK(f.view().volume == 44);
    f.key("ArrowDown");
    f.key("ArrowDown");
    CHECK(f.view().volume == 40);
    f.input(UsbInput::Type::Wheel, "slider", -2);
    f.tick();
    CHECK(f.view().volume == 42);
    f.input(UsbInput::Type::Wheel, "slider", 2);
    f.input(UsbInput::Type::Wheel, "slider", 2);
    f.tick();
    CHECK(f.view().volume == 38);
    f.input(UsbInput::Type::Volume, "", 400);
    f.tick();
    CHECK(f.view().volume == 100);
    // Muet : le curseur garde sa position, tout changement de volume rétablit le son (EF-VOL-05)
    f.key("m");
    CHECK(f.view().muted && f.view().volumeShown && f.view().volume == 100);
    f.press("mute");
    CHECK(!f.view().muted);
    f.press("mute");
    CHECK(f.view().muted);
    f.input(UsbInput::Type::Volume, "", 60);
    f.tick();
    CHECK(!f.view().muted && f.view().volume == 60);
    // En veille, le curseur ne réagit pas
    f.press("power");
    f.input(UsbInput::Type::Volume, "", 10);
    f.tick();
    CHECK(f.view().volume == 60);
}

void testResume() {
    Fixture f;
    f.ready();
    f.input(UsbInput::Type::Volume, "", 33);
    f.tick();
    f.press("shuffle");
    f.play();
    f.press("next");
    CHECK(f.until([&] { return f.view().number == 2 && f.view().position > 0.3; }));
    const std::string title = f.view().title;
    const std::string artist = f.view().artist;
    f.controller->powerOff();
    CHECK(f.view().screen == Screen::Standby);
    // Réveil : la lecture n'est pas relancée, la reprise est proposée 5 s (EF-PLY-12, 18)
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().screen == Screen::Resume; }));
    CHECK(f.view().resumeTitle == title);
    CHECK(f.view().volume == 33 && f.view().shuffle == 1);          // volume et modes mémorisés (EF-PLY-17)
    CHECK(f.rig.engine->status().state == EngineState::Stopped);
    // Lecture accepte
    f.press("play");
    CHECK(f.until([&] { return f.view().screen == Screen::Playing; }));
    CHECK(f.view().title == title && f.view().artist == artist);
    // Stop ignore, 5 s sans réponse ignorent aussi
    f.controller->powerOff();
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().screen == Screen::Resume; }));
    f.press("stop");
    CHECK(f.view().screen == Screen::Stopped);
    f.controller->powerOff();
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().screen == Screen::Resume; }));
    f.tick(5100);
    CHECK(f.view().screen == Screen::Stopped);

    // Nouveau lancement du programme : même base, même reprise
    f.controller->powerOff();
    f.controller.reset();
    f.make();
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().screen == Screen::Resume || f.view().screen == Screen::Stopped; }));
}

// Reprise d'une piste disparue : au début de la portée (EF-PLY-12)
void testResumeMissingTrack() {
    Fixture f(true, false);
    ResumeState state;
    state.trackPath = "Alice/Hits/99-disparue.mp3";
    state.position = 100.0;
    state.scopeKind = ScopeKind::Key;
    state.volume = 50;
    CHECK(f.store->saveResume("KEY1", state));
    f.make();
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().screen == Screen::Resume; }));
    CHECK(f.view().resumeTitle == "99-disparue");
    CHECK(f.until([&] { return f.view().hasKey && !f.view().scanning && f.view().trackCount == 5; }));
    f.press("play");
    CHECK(f.until([&] { return f.view().screen == Screen::Playing; }));
    CHECK(f.view().number == 1);                                    // début de la portée
    CHECK(f.view().position < 5.0);                                 // et non à 100 s
}

void testRemoval() {
    Fixture f;
    f.ready();
    f.play();
    const auto begin = std::chrono::steady_clock::now();
    // L'éjection demandée par le système arrête tout, de façon synchrone (EF-SRC-12)
    f.watcher->emit(DeviceEvent::Type::RemovalRequested, f.keyInfo);
    CHECK(secondsSince(begin) < 2.0);
    CHECK(f.rig.engine->status().state == EngineState::Stopped);
    // Puis la clé disparaît
    f.watcher->emit(DeviceEvent::Type::Removed, f.keyInfo);
    f.tick();
    CHECK(!f.view().hasKey && f.view().screen == Screen::NoKey && f.view().led == LedState::Off);
    CHECK(f.sources->keys().empty());
    // Arrachée en pleine lecture
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().hasKey && f.view().trackCount == 5; }));
    f.play();
    f.watcher->emit(DeviceEvent::Type::Removed, f.keyInfo);
    CHECK(f.until([&] { return f.view().screen == Screen::NoKey; }));
    f.rig.sync();
    CHECK(f.rig.engine->status().state == EngineState::Stopped);
    // Rebranchée : la clé est là, la reprise est proposée
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().screen == Screen::Resume; }));
}

void testErrors() {
    Fixture f;
    f.ready();
    // Clé sans fichier audio
    TempDir empty("ctl-empty");
    UsbKey other = physicalKey("KEY2", "VIDE", empty.path().string());
    f.watcher->emit(DeviceEvent::Type::Arrived, other);
    f.press("source");
    f.press("next");
    f.press("play");
    CHECK(f.until([&] { return f.view().keyName == "VIDE" && !f.view().scanning; }));
    f.press("play");
    CHECK(f.view().screen == Screen::Error && f.view().errorTitle == "AUCUN FICHIER AUDIO");
    CHECK(f.view().led == LedState::Error);
    // Le message s'efface seul après 4 s
    f.tick(4100);
    CHECK(f.view().screen == Screen::Stopped);
    // Echap le ferme aussi
    f.press("play");
    CHECK(f.view().screen == Screen::Error);
    f.key("Escape");
    CHECK(f.view().screen == Screen::Stopped);
}

void testAacMissing() {
    // Machine sans décodeur AAC : la piste est sautée et signalée (EF-FMT-12)
    TempDir library("ctl-aac");
    CHECK(copyTrack(library.path(), "Artiste/Album/01.m4a", "sinus1.aac.m4a"));
    CHECK(copyTrack(library.path(), "Artiste/Album/02.flac", "sinus2.flac"));
    Fixture f(false);
    f.library.path();                                               // (clé vide du Fixture, non utilisée)
    UsbKey key = physicalKey("AAC", "AAC", library.path().string());
    f.watcher->emit(DeviceEvent::Type::Arrived, key);
    f.controller->powerOn();
    CHECK(f.until([&] { return f.view().hasKey && !f.view().scanning && f.view().trackCount == 2; }));
    f.press("play");
    CHECK(f.until([&] { return f.view().screen == Screen::Error || f.view().number == 2; }));
    // Popup d'aide (EF-FMT-12) : titre et consignes, une fois par mise en marche ; Lecture ferme
    CHECK(f.until([&] { return f.view().screen == Screen::DecoderHelp; }, 5000));
    CHECK(f.view().helpLines.size() >= 4 && f.view().helpLines[0].find("AAC") != std::string::npos);
    f.press("play");
    CHECK(f.view().screen != Screen::DecoderHelp);
}

// Menu de la clé virtuelle sélectionnée, par la fenêtre de configuration
void openFolderMenu(Fixture& f) {
    f.input(UsbInput::Type::ManageKeys, "");
    f.tick();
    f.press("play");
}

// Sous-menu d'une clé virtuelle : RENOMMER, RETIRER (P16)
void testKeyMenu() {
    Fixture f;
    f.ready();
    TempDir music("ctl-menu");
    CHECK(makeTrack(music.path(), "Zoe/Nouveau/01.flac", "sinus3.flac", Tags{"Piste", "Zoe", "Nouveau", "", "", 1, 0, 2020}));
    f.picker.result = music.path();
    std::error_code canonicalError;
    for (const fs::path& form : {music.path(), fs::weakly_canonical(music.path(), canonicalError)}) {
        f.probe->set(cdp::pathToUtf8(form), true);
    }
    f.press("source");
    f.press("next");
    f.press("play");
    CHECK(f.until([&] { return f.view().keyKind == UsbKey::Kind::LocalFolder && f.view().trackCount == 1; }));
    const std::string original = f.view().keyName;

    f.press("source");
    CHECK(f.view().sourceSelected == 1);
    f.press("previous");
    f.hold("play", 700);                    // plus d'appui long : la clé est validée
    CHECK(f.view().screen != Screen::SourceMenu);
    CHECK(f.until([&] { return f.view().keyKind == UsbKey::Kind::Physical && f.view().trackCount == 5; }));

    // Fenêtre de configuration : la liste s'ouvre sur la clé virtuelle, Lecture ouvre son menu
    f.input(UsbInput::Type::ManageKeys, "");
    f.tick();
    CHECK(f.view().screen == Screen::SourceSelect && f.view().sourceSelected == 1);
    f.press("play");
    CHECK(f.view().screen == Screen::SourceMenu);
    CHECK(f.view().menuEntries == (std::vector<std::string>{"RENOMMER", "RETIRER"}));
    CHECK(f.view().menuKeyName == original);
    f.press("next");
    CHECK(f.view().menuSelected == 1);
    f.press("next");
    CHECK(f.view().menuSelected == 1);                              // borné
    f.press("previous");
    // Stop ferme le sous-menu, sans quitter la liste
    f.press("stop");
    CHECK(f.view().screen == Screen::SourceSelect);

    // Toucher le nom dans l'afficheur : même sous-menu
    f.input(UsbInput::Type::PointerDown, "lcd");
    f.input(UsbInput::Type::PointerUp, "lcd");
    f.tick();
    CHECK(f.view().screen == Screen::SourceMenu);
    f.key("Escape");
    CHECK(f.view().screen == Screen::SourceSelect);

    // RENOMMER : saisie au clavier, 30 caractères au plus, Retour arrière, accents conservés
    openFolderMenu(f);
    f.press("play");
    CHECK(f.view().screen == Screen::Rename && f.view().renameText == original);
    for (size_t i = 0; i < original.size(); ++i) {
        f.key("Backspace");
    }
    CHECK(f.view().renameText.empty());
    for (const char* c : {"Z", "o", "e", " ", "\xC3\xA9"}) {
        f.key(c);
    }
    f.key("Shift");                                                 // une touche nommée n'est pas du texte
    f.key("ArrowLeft");
    CHECK(f.view().renameText == "Zoe \xC3\xA9");
    for (int i = 0; i < 40; ++i) {
        f.key("a");
    }
    CHECK(f.view().renameText.size() == std::string("Zoe \xC3\xA9").size() + 25);   // 30 caractères
    // Annuler garde l'ancien nom
    f.key("Escape");
    CHECK(f.view().screen == Screen::SourceSelect);
    CHECK(f.sources->keys()[1].label == original);
    openFolderMenu(f);
    f.press("play");
    for (size_t i = 0; i < original.size(); ++i) {
        f.key("Backspace");
    }
    for (const char* c : {"Z", "o", "e", " ", "\xC3\xA9"}) {
        f.key(c);
    }
    f.key("Enter");
    CHECK(f.view().screen == Screen::SourceSelect);
    CHECK(f.sources->keys()[1].label == "Zoe \xC3\xA9");
    // Un nom vide n'est pas enregistré
    openFolderMenu(f);
    f.press("play");
    for (int i = 0; i < 10; ++i) {
        f.key("Backspace");
    }
    f.key("Enter");
    CHECK(f.sources->keys()[1].label == "Zoe \xC3\xA9");

    // RETIRER : la clé insérée est éjectée, retirée de la liste, ses fichiers restent
    f.press("play");
    CHECK(f.until([&] { return f.view().keyKind == UsbKey::Kind::LocalFolder && f.view().trackCount == 1; }));
    f.press("source");
    CHECK(f.view().sourceSelected == 1);
    openFolderMenu(f);
    f.press("next");
    f.press("play");
    CHECK(f.view().screen == Screen::SourceSelect);
    CHECK(f.sources->keys().size() == 1);
    CHECK(!f.view().hasKey);
    CHECK(f.view().sources.size() == 2 && f.view().sources[1].add);
    CHECK(fs::exists(music.path() / "Zoe/Nouveau/01.flac"));

    // Sans action pendant 8 s, la liste se ferme (le sous-menu aussi : même minuterie)
    f.press("source");
    f.press("source");
    CHECK(f.view().screen == Screen::SourceSelect);
    f.tick(8100);
    CHECK(f.view().screen == Screen::NoKey);
}

} // namespace

// Spectre du son entendu et pochette de l'album en cours (EF-UI-03, EF-COV-01)
void testCoverAndSpectrum() {
    Fixture f;
    // Image du dossier de l'album d'Alice : rouge, 60 x 60
    {
        std::vector<uint8_t> pixels(60 * 60 * 3);
        for (size_t i = 0; i < pixels.size(); i += 3) {
            pixels[i] = 220;
            pixels[i + 1] = 10;
            pixels[i + 2] = 10;
        }
        const std::string path = (f.library.path() / "Alice" / "Hits" / "cover.png").string();
        CHECK(stbi_write_png(path.c_str(), 60, 60, 3, pixels.data(), 60 * 3) != 0);
    }
    f.ready();
    CHECK(f.view().cover == nullptr && f.view().spectrum.empty());
    f.play();
    CHECK(f.until([&] { return f.view().cover != nullptr; }));
    CHECK(f.view().cover->width == 60 && f.view().cover->rgba[0] > 200 && f.view().cover->rgba[1] < 40);
    const uint64_t revision = f.view().coverRevision;
    CHECK(revision > 0);

    // Le son joué : 14 colonnes, au moins une bande allumée, aucune au-delà de 12 rangées
    CHECK(f.until([&] {
        for (const int level : f.view().spectrum) {
            if (level > 0) {
                return true;
            }
        }
        return false;
    }));
    CHECK(f.view().spectrum.size() == 14);
    CHECK(f.view().levelLeft > -60 && f.view().levelRight > -60);      // vu-mètres
    for (const int level : f.view().spectrum) {
        CHECK(level >= 0 && level <= 12);
    }

    // Même album, piste suivante : même pochette, sans nouvelle demande
    f.press("next");
    CHECK(f.until([&] { return f.view().number == 2; }));
    CHECK(f.view().coverRevision == revision && f.view().cover != nullptr);

    // En pause, le spectre s'éteint
    f.press("play");
    CHECK(f.until([&] { return f.view().paused; }));
    CHECK(f.view().spectrum.empty());

    // À l'arrêt, la pochette disparaît
    f.press("stop");
    CHECK(f.until([&] { return f.view().screen == Screen::Stopped; }));
    CHECK(f.view().cover == nullptr && f.view().coverRevision > revision);
}

// ------------------------------------------------------------------ pochettes en ligne (J6)
std::string redPng(int side) {
    std::vector<uint8_t> pixels(static_cast<size_t>(side) * side * 3);
    for (size_t i = 0; i < pixels.size(); i += 3) {
        pixels[i] = 220;
        pixels[i + 1] = 10;
        pixels[i + 2] = 10;
    }
    std::string out;
    stbi_write_png_to_func([](void* context, void* data, int size) {
        static_cast<std::string*>(context)->append(static_cast<const char*>(data), static_cast<size_t>(size));
    }, &out, side, side, 3, pixels.data(), side * 3);
    return out;
}

std::string releaseGroupReply(const char* id, const char* title, const char* artist) {
    return std::string("{\"release-groups\":[{\"id\":\"") + id + "\",\"score\":100,\"title\":\"" + title +
           "\",\"primary-type\":\"Album\",\"artist-credit\":[{\"name\":\"" + artist + "\"}]}]}";
}

// Enrichissement de toute la clé en tâche de fond (issue #24) : chaque album devient une tâche
// persistante ; au lancement suivant, rien n'est redemandé
void testLibraryEnrichment() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    Fixture f(true, false);
    f.http = std::make_shared<usbtest::FakeHttp>();
    f.contact = "moi@exemple.org";
    f.http->ok("/release-group/?query=releasegroup:\"Hits\" AND artist:\"Alice\"",
               releaseGroupReply("rg-hits-1", "Hits", "Alice"));
    f.http->ok("/release-group/rg-hits-1/front-500", redPng(300));
    f.make();
    f.ready();                                                      // sans lecture : rien n'est affiché
    CHECK(f.until([&] { return f.view().coverJobsTotal == 2 && f.view().coverJobsDone == 2; }));
    const auto hits = f.store->coverJob(cdp::coverKey("Alice", "Hits"));
    CHECK(hits && hits->state == CoverJob::Found && hits->cacheName == "cover_rg-rg-hits-1");
    CHECK(hits && hits->titles.size() == 2 && hits->year == 2001);
    const auto kob = f.store->coverJob(cdp::coverKey("Miles Davis", "Kind of Blue"));
    CHECK(kob && kob->state == CoverJob::None);
    // Déclinaisons aux tailles de l'interface
    CHECK(fs::exists(f.state / "cache" / "cover_rg-rg-hits-1.png"));
    CHECK(fs::exists(f.state / "cache" / "cover_rg-rg-hits-1_128.png"));
    CHECK(fs::exists(f.state / "cache" / "cover_rg-rg-hits-1_256.png"));
    // Lancement suivant : la file est vide, aucune requête
    const size_t calls = f.http->count();
    f.controller.reset();
    f.make();
    f.ready();
    for (int i = 0; i < 60; ++i) {
        f.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(f.view().coverJobsTotal == 2 && f.view().coverJobsDone == 2);
    CHECK(f.http->count() == calls);
}

// Carrousel des pochettes (issue #25) : pochette du cache ou CD vierge, déplacements et entrée
void testCarousel() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    Fixture f(true, false);
    f.http = std::make_shared<usbtest::FakeHttp>();
    f.contact = "moi@exemple.org";
    f.http->ok("/release-group/?query=releasegroup:\"Hits\" AND artist:\"Alice\"",
               releaseGroupReply("rg-hits-1", "Hits", "Alice"));
    f.http->ok("/release-group/rg-hits-1/front-500", redPng(300));
    f.make();
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel && !f.view().scanning; }));
    const auto center = [&]() -> CarouselItemView {
        for (const CarouselItemView& item : f.view().carousel.items) {
            if (item.offset == 0) {
                return item;
            }
        }
        return {};
    };
    CHECK(f.view().carousel.count == 2 && f.view().carousel.position == 0);
    CHECK(f.view().carousel.items.size() == 2);                         // le centre et sa voisine de droite
    CHECK(center().artist == "Alice" && center().album == "Hits");
    // La pochette trouvée par l'enrichissement arrive, dans sa déclinaison de 256 pixels
    CHECK(f.until([&] { return center().art != nullptr; }));
    CHECK(center().art->width == 256 && center().art->rgba[0] > 200);
    // Kind of Blue n'a pas de pochette : CD vierge (aucune image), artiste et album donnés
    CHECK(f.view().carousel.items[1].offset == 1 && f.view().carousel.items[1].art == nullptr);
    CHECK(f.view().carousel.items[1].artist == "Miles Davis" && f.view().carousel.items[1].album == "Kind of Blue");
    // Déplacements : touches, clavier, molette, toucher d'une pochette latérale
    f.press("next");
    CHECK(f.view().carousel.position == 1 && center().album == "Kind of Blue");
    f.press("next");                                                    // déjà au bout
    CHECK(f.view().carousel.position == 1);
    f.key("ArrowLeft");
    CHECK(f.view().carousel.position == 0);
    f.input(UsbInput::Type::Wheel, "carousel", 1);
    f.tick();
    CHECK(f.view().carousel.position == 1);
    f.press("carousel:item:-1");
    CHECK(f.view().carousel.position == 0);
    f.press("carousel:previous");
    CHECK(f.view().carousel.position == 0);
    f.key("m");                                                         // saisie : l'artiste en M
    CHECK(f.view().carousel.position == 1);
    f.press("carousel:previous");
    // La pochette centrale ouvre l'album : file chargée, titres affichés, Lecture le joue
    f.press("carousel:item:0");
    CHECK(f.until([&] { return f.view().screen == Screen::Playing; }) && !f.view().carousel.open);
    CHECK(f.view().upcoming.size() == 2 && f.view().album == "Hits");
    // Le premier titre démarre tout seul (issue #27)
    CHECK(f.until([&] { return f.rig.engine->status().state == EngineState::Playing; }));
    CHECK(f.view().upcoming[0].current);
    CHECK(f.view().album == "Hits");
    // DOSS. : le carrousel, centré sur l'album en cours
    f.press("navigate");
    CHECK(f.view().screen == Screen::Carousel && center().album == "Hits");
    f.press("next");
    f.key("Escape");                                                    // Échap le ferme
    CHECK(f.view().screen == Screen::Playing && f.view().album == "Hits");
}

// Boutons DOSS., STOP et LECTURE (issue #27)
void testFolderButtons() {
    Fixture f;
    f.ready();
    // Appui court sur DOSS. avec une source accessible : le carrousel
    f.press("navigate");
    CHECK(f.view().screen == Screen::Carousel);
    f.press("navigate");                                            // le carrousel se referme
    CHECK(f.view().screen != Screen::Carousel);
    // Fenêtre de configuration : le choix de la source
    f.input(UsbInput::Type::ChooseSource, "");
    f.tick();
    CHECK(f.view().screen == Screen::SourceSelect);
    f.press("stop");
    // Source inaccessible (clé arrachée) : l'appui court affiche le choix de la source
    f.watcher->emit(DeviceEvent::Type::Removed, f.keyInfo);
    f.tick(5000);
    f.press("navigate");
    CHECK(f.view().screen == Screen::SourceSelect);
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().hasKey && !f.view().scanning && f.view().trackCount == 5; }));
    f.press("stop");
    // Stop sur un album chargé et non démarré : son répertoire, puis on remonte
    f.press("navigate");
    f.press("carousel:item:0");                                     // l'album démarre
    CHECK(f.until([&] { return f.rig.engine->status().state == EngineState::Playing; }));
    f.press("stop");
    CHECK(f.until([&] { return f.rig.engine->status().state == EngineState::Stopped; }));
    f.press("stop");
    CHECK(f.view().screen == Screen::Navigation && f.view().navLevel == "DOSSIERS");
    CHECK(f.view().navEntries[0] != "<parent>" && f.view().navEntries[0] != "Hits/");   // la piste en cours
    f.press("stop");
    CHECK(f.view().navEntries[0] == "Hits/");
    f.press("stop");
    CHECK(f.view().navEntries[0] == "Alice/");
    // Appui long sur Lecture devant le répertoire d'un artiste : carrousel sur son premier album
    f.hold("play", 3000);
    CHECK(f.view().screen == Screen::Carousel);
    bool alice = false;
    for (const CarouselItemView& item : f.view().carousel.items) {
        alice = alice || (item.offset == 0 && item.artist == "Alice");
    }
    CHECK(alice);
}

// Image de remplacement : un seul calcul, des pixels opaques
void testBlankCd() {
    const auto image = blankCdImage();
    CHECK(image && image->width == kBlankCdSide && image->height == kBlankCdSide);
    CHECK(image && image->rgba.size() == static_cast<size_t>(kBlankCdSide) * kBlankCdSide * 4);
    CHECK(blankCdImage() == image);
    if (image) {
        const auto at = [&](int x, int y) { return &image->rgba[(static_cast<size_t>(y) * kBlankCdSide + x) * 4]; };
        CHECK(at(5, 5)[0] < 60 && at(5, 5)[3] == 255);                 // bord du boîtier : noir
        CHECK(at(kBlankCdSide / 2 + 120, kBlankCdSide / 2)[0] > 120);  // surface du CD : argentée
    }
}

void testOnlineCover() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    // Aucune image locale : le cache commun, puis MusicBrainz et Cover Art Archive (EF-COV-01)
    {
        Fixture f(true, false);
        f.http = std::make_shared<usbtest::FakeHttp>();
        f.contact = "moi@exemple.org";
        f.http->ok("/release-group/?query=releasegroup:\"Hits\" AND artist:\"Alice\"",
                   releaseGroupReply("rg-hits-1", "Hits", "Alice"));
        f.http->ok("/release-group/rg-hits-1/front-500", redPng(80));
        f.make();
        f.ready();
        f.play();                                                   // Alice vient en premier
        CHECK(f.view().album == "Hits");
        CHECK(f.until([&] { return f.view().cover != nullptr; }));
        CHECK(f.view().cover->width == 80 && f.view().cover->rgba[0] > 200 && f.view().cover->rgba[1] < 40);
        // Une seule recherche de l'album, même si l'enrichissement de la clé le demande aussi
        CHECK(f.http->countContaining("releasegroup:\"Hits\" AND artist") == 1);
        CHECK(f.http->calls()[0].userAgent == "CDPlat-in3D/9.9 ( moi@exemple.org )");
        CHECK(fs::exists(f.state / "cache" / "cover_rg-rg-hits-1.png"));
        // Même album, piste suivante : aucune nouvelle demande
        const size_t calls = f.http->count();
        f.press("next");
        for (int i = 0; i < 30; ++i) {
            f.tick();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(f.http->count() == calls);                            // la lecture a pu se terminer : peu importe
    }
    // Image dans le dossier de l'album : elle prime, MusicBrainz n'est pas interrogé
    {
        Fixture f(true, false);
        f.http = std::make_shared<usbtest::FakeHttp>();
        f.contact = "moi@exemple.org";
        const std::string path = (f.library.path() / "Alice" / "Hits" / "cover.png").string();
        const std::string png = redPng(60);
        std::ofstream(path, std::ios::binary).write(png.data(), static_cast<std::streamsize>(png.size()));
        f.make();
        f.ready();
        f.play();
        CHECK(f.until([&] { return f.view().cover != nullptr; }));
        CHECK(f.view().cover->width == 60);
        // L'enrichissement de la clé cherche en ligne en tâche de fond (rien n'est trouvé ici) ;
        // l'image locale affichée n'est pas remplacée
        CHECK(f.until([&] { return f.view().coverJobsTotal == 2 && f.view().coverJobsDone == 2; }));
        CHECK(f.http->countContaining("front") == 0);
    }
    // Réglage « pochettes locales : non » : la pochette vient du réseau même avec une image locale
    {
        Fixture f(true, false);
        f.http = std::make_shared<usbtest::FakeHttp>();
        f.contact = "moi@exemple.org";
        const std::string path = (f.library.path() / "Alice" / "Hits" / "cover.png").string();
        const std::string png = redPng(60);
        std::ofstream(path, std::ios::binary).write(png.data(), static_cast<std::streamsize>(png.size()));
        f.http->ok("/release-group/?query=releasegroup:\"Hits\" AND artist:\"Alice\"",
                   releaseGroupReply("rg-hits-1", "Hits", "Alice"));
        f.http->ok("/release-group/rg-hits-1/front-500", redPng(70));
        f.localCovers = false;
        f.make();
        f.ready();
        f.play();
        CHECK(f.until([&] { return f.view().cover != nullptr; }));
        CHECK(f.view().cover->width == 70);
    }
}

void testContactRequired() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    // Sans adresse de contact : aucune requête, un message une seule fois (EF-COV-10)
    Fixture f(true, false);
    f.http = std::make_shared<usbtest::FakeHttp>();
    f.make();
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    // L'enrichissement de la clé (issue #24) rencontre l'absence d'adresse dès l'index prêt
    CHECK(f.until([&] { return f.view().screen == Screen::Error; }));
    CHECK(f.view().errorTitle == "POCHETTES EN LIGNE" && f.view().errorDetail == "ADRESSE REQUISE");
    CHECK(f.until([&] { return f.view().screen != Screen::Error; }, 8000));         // il s'efface
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel; }));
    CHECK(f.view().coverJobsTotal == 2 && f.view().coverJobsDone == 0);            // restent à faire
    f.press("stop");
    f.play();
    // Autre album, par la navigation : plus de message
    f.press("navigate:artists");
    f.press("next");
    f.press("next");
    f.press("play");
    f.press("next");
    f.press("play");
    f.press("play");
    CHECK(f.until([&] { return f.view().screen == Screen::Playing && f.view().album == "Kind of Blue"; }));
    for (int i = 0; i < 60; ++i) {
        f.tick();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        CHECK(f.view().screen != Screen::Error);
    }
    CHECK(f.http->count() == 0);
}

void testContactInput() {
    // Adresse absente : saisie sur l'écran, clavier de l'écran, à chaque lancement tant qu'elle manque
    Fixture f(true, false);
    f.http = std::make_shared<usbtest::FakeHttp>();
    f.askContact = true;
    f.make();
    f.controller->powerOn();
    f.tick();
    CHECK(f.view().screen == Screen::Contact && f.view().contactText.empty());
    auto type = [&](const std::string& text) {
        for (const char c : text) {
            f.input(UsbInput::Type::Key, std::string(1, c));
        }
        f.tick();
    };
    type("Moi@Exemple");
    CHECK(f.view().contactText == "moi@exemple");                   // minuscules
    f.input(UsbInput::Type::Key, "Enter");
    f.tick();
    CHECK(f.view().screen == Screen::Contact && f.view().contactRefused);   // pas de point : refusée
    type(".org");
    CHECK(!f.view().contactRefused && f.view().contactText == "moi@exemple.org");
    f.input(UsbInput::Type::Key, "Enter");
    f.tick();
    CHECK(f.view().screen != Screen::Contact);
    // Mémorisée : plus demandée
    f.controller->powerOff();
    f.controller->powerOn();
    f.tick();
    CHECK(f.view().screen != Screen::Contact);
    // « Plus tard » : fermée sans adresse
    Fixture g(true, false);
    g.http = std::make_shared<usbtest::FakeHttp>();
    g.askContact = true;
    g.make();
    g.controller->powerOn();
    g.tick();
    CHECK(g.view().screen == Screen::Contact);
    g.press("stop");
    CHECK(g.view().screen != Screen::Contact);
}

void testNeighbourCovers() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    Fixture f(true, false);
    f.http = std::make_shared<usbtest::FakeHttp>();
    f.contact = "moi@exemple.org";
    for (const char* album : {"A", "B", "C", "D", "E", "F"}) {
        Tags t;
        t.artist = "Zed";
        t.album = std::string("Album ") + album;
        t.title = "Titre";
        t.track = 1;
        CHECK(makeTrack(f.library.path(), std::string("Zed/Album ") + album + "/01.flac", "sinus1.flac", t));
    }
    f.make();
    f.controller->powerOn();
    f.watcher->emit(DeviceEvent::Type::Arrived, f.keyInfo);
    CHECK(f.until([&] { return f.view().hasKey && !f.view().scanning && f.view().trackCount == 11; }));
    CHECK(f.until([&] { return f.view().screen == Screen::Carousel; }));
    f.press("stop");
    f.press("navigate:artists");                                            // la liste des artistes
    CHECK(f.view().screen == Screen::Navigation);
    for (int i = 0; i < 4; ++i) {
        f.press("next");                                            // Zed
    }
    CHECK(f.view().navEntries[0] == "Zed");
    f.press("play");                                                // ses albums
    CHECK(f.view().navLevel == "ALBUMS");
    // Sélection sur « TOUT L'ARTISTE » : les deux albums suivants sont cherchés d'avance
    CHECK(f.until([&] { return f.http->countContaining("\"Album B\"") >= 1; }));
    CHECK(f.http->countContaining("\"Album A\"") >= 1);
    CHECK(f.http->countContaining("\"Album D\"") == 0);
    f.press("next");
    f.press("next");
    CHECK(f.until([&] { return f.http->countContaining("\"Album D\"") >= 1; }));
    CHECK(f.http->countContaining("\"Album F\"") == 0);             // au plus 2 de chaque côté
}

int main() {
    // Les réglages de l'égaliseur vont dans un dossier temporaire
    const auto eqState = std::filesystem::temp_directory_path() / "cdplat-test-usb-eq";
    std::filesystem::remove_all(eqState);
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", cdp::pathToUtf8(eqState).c_str());
    testPowerAndNoKey();
    testInsertAndScan();
    testInsertWhileStandby();
    testPlayback();
    testModes();
    testRepeatOne();
    testNavigation();
    testNavigationKeysAndTimeout();
    testSourceList();
    testLcdClick();
    testSwitchKeys();
    testVolume();
    testSystemVolume();
    testAlbumEqualizer();
    testResume();
    testResumeMissingTrack();
    testRemoval();
    testErrors();
    testAacMissing();
    testKeyMenu();
    testCoverAndSpectrum();
    testOnlineCover();
    testLibraryEnrichment();
    testCarousel();
    testFolderButtons();
    testBlankCd();
    testContactRequired();
    testContactInput();
    testNeighbourCovers();
    return TEST_RESULT();
}
