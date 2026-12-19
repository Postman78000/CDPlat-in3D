// Contrat des styles : adaptateurs du tuner et du lecteur USB, catalogue des champs et des commandes
#include "../style/adaptateurs/radio_adapter.h"
#include "../style/adaptateurs/usb_adapter.h"
#include "test_check.h"

#include "style/adaptateurs/eq_window.h"
#include "style/adaptateurs/folder_window.h"
#include "core/cd_play_order.h"

#include <cstdlib>
#include <filesystem>
#include <set>
#include <thread>

using namespace cdpstyle;

namespace {

// Tout ce qu'un adaptateur produit est au catalogue, avec le bon type
void checkCatalog(const ScreenState& state) {
    for (const auto& [name, value] : state.fields) {
        const FieldSpec* spec = findField(name);
        CHECK(spec != nullptr);
        if (spec) {
            CHECK(value.index() == static_cast<size_t>(spec->type));
        }
    }
    for (const auto& command : state.commands) {
        CHECK(isKnownCommand(command.first));
    }
}

void testCommon() {
    CHECK(formatClock(245) == "4:05" && formatClock(0) == "0:00" && formatClock(-1).empty());
    ScreenState s;
    s.set("titre", "");
    CHECK(!s.has("titre"));
    s.set("volume", 12);
    CHECK(s.number("volume") == 12 && s.text("volume").empty());
}

void testRadio() {
    webradio::RadioView view;
    view.power = true;
    view.state = webradio::StreamState::Live;
    view.station = "Station A";
    view.title = "—";
    view.genre = "JAZZ";
    view.position = "P1";
    view.volume = 40;
    view.presets[0].filled = true;
    view.presets[0].active = true;
    view.presets[0].name = "Station A";
    view.buttons["play"] = {false, true, true};

    const ScreenState s = radioState(view);
    checkCatalog(s);
    CHECK(s.text("principal") == "Station A" && s.text("genre") == "JAZZ" && s.flag("direct"));
    CHECK(!s.has("titre"));                              // « — » : champ absent
    CHECK(s.memories.size() == 64 && s.memories[0].current && !s.memories[1].filled);
    CHECK(s.command("lecture").available);
    CHECK(s.window.kind == WindowKind::None);

    auto inputs = radioInputs({"memoire", Phase::Press, 3}, s);
    CHECK(inputs.size() == 1 && inputs[0].text == "preset3" &&
          inputs[0].type == webradio::RadioInput::Type::PointerDown);
    CHECK(radioInputs({"memoire", Phase::Tap, 65}, s).empty());
    inputs = radioInputs({"volume", Phase::Tap, 55}, s);
    CHECK(inputs.size() == 1 && inputs[0].index == 15);
    CHECK(radioInputs({"source.usb"}, s).size() == 2);
    CHECK(radioInputs({"ejecter"}, s).empty());
    CHECK(radioInputs({"fenetre.fermer"}, s).empty());   // aucune fenêtre ouverte

    // Bouton unique Lecture/Arrêt : arrête le flux qui joue ou se connecte, le lance sinon
    CHECK(radioInputs({"lecture"}, s)[0].text == "stop");
    view.state = webradio::StreamState::Connecting;
    CHECK(radioInputs({"lecture"}, radioState(view))[0].text == "stop");
    view.state = webradio::StreamState::Stopped;
    CHECK(radioInputs({"lecture"}, radioState(view))[0].text == "play");
    view.state = webradio::StreamState::Live;

    view.countries.visible = true;
    view.countries.items = {{"FR", "France", 12, false}};
    const ScreenState open = radioState(view);
    CHECK(open.window.kind == WindowKind::List && open.window.items.size() == 1);
    inputs = radioInputs({"fenetre.choisir", Phase::Tap, 0}, open);
    CHECK(inputs.size() == 1 && inputs[0].type == webradio::RadioInput::Type::ListSelect);
    CHECK(radioInputs({"lecture"}, open)[0].text == "play");   // valide le choix

    view.power = false;
    CHECK(!radioState(view).has("principal"));
}

void testUsb() {
    using cdpusb::UsbInput;
    cdpusb::UsbView view;
    view.power = true;
    view.screen = cdpusb::Screen::Playing;
    view.artist = "Artiste";
    view.title = "Deux";
    view.number = 2;
    view.total = 3;
    view.position = 30;
    view.duration = 120;
    view.shuffle = 1;
    view.upcoming = {{1, "Un", 100, false}, {2, "Deux", 120, true}, {3, "Trois", 0, false}};
    auto cover = std::make_shared<cdpusb::CoverImage>();
    cover->width = cover->height = 1;
    cover->rgba = {1, 2, 3, 4};
    view.cover = cover;

    ScreenState s = usbState(view);
    checkCatalog(s);
    CHECK(s.text("etat") == "lecture" && s.text("reste") == "-1:30" && s.number("progression") == 0.25);
    CHECK(s.list.size() == 2 && s.list[0].current && s.list[1].detail.empty());
    CHECK(s.text("suivant") == "Trois");
    CHECK(s.cover.rgba && s.cover.rgba->size() == 4 && s.cover.width == 1);

    auto inputs = usbInputs({"volume.pas", Phase::Tap, 2}, s);
    CHECK(inputs.size() == 1 && inputs[0].index == -2 && inputs[0].text == "slider");
    inputs = usbInputs({"source.radio"}, s);
    CHECK(inputs.size() == 2 && inputs[1].text == "switch:radio");

    view.screen = cdpusb::Screen::SourceSelect;
    view.sources = {{"Clé A"}, {"Clé B"}, {"Clé C"}};
    view.sourceSelected = 0;
    s = usbState(view);
    checkCatalog(s);
    CHECK(s.window.kind == WindowKind::List && s.window.items.size() == 3);
    inputs = usbInputs({"fenetre.choisir", Phase::Tap, 2}, s);   // aller à la ligne, puis la valider
    CHECK(inputs.size() == 4 && inputs[1].index == 2 && inputs[3].index == 0 && inputs[3].text == "lcd");
    CHECK(usbInputs({"fenetre.choisir", Phase::Tap, 0}, s).size() == 2);
    CHECK(usbInputs({"fenetre.choisir", Phase::Tap, 7}, s).empty());

    view.power = false;
    CHECK(!usbState(view).has("principal"));
}

} // namespace

// Réglages écrits dans un dossier temporaire, jamais dans celui de l'utilisateur
void testEqualizer() {
    const auto directory = std::filesystem::temp_directory_path() / "cdp_test_eq_window";
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
#ifdef _WIN32
    _putenv_s("CDPLAT_IN3D_STATE_DIR", directory.string().c_str());
#else
    setenv("CDPLAT_IN3D_STATE_DIR", directory.string().c_str(), 1);
#endif
    const auto now = EqWindow::Clock::now();
    const auto device = cdp::EqDevice::Cd;
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(device);
    EqWindow eq;
    CHECK(eq.window(now).kind == WindowKind::None);
    eq.open(device);
    CHECK(eq.window(now).levels.size() == 31);
    eq.handle({"egaliseur.bande", Phase::Press, 3, "65"}, now);
    CHECK(settings.gain(3) == 6.5f && eq.window(now).levels[3] == 65 && eq.window(now).selected == 3);
    CHECK(!std::filesystem::exists(cdp::equalizerFile(device)));   // pas d'écriture pendant le glissé
    eq.handle({"egaliseur.bande", Phase::Release, 3, ""}, now);
    CHECK(std::filesystem::exists(cdp::equalizerFile(device)));
    eq.handle({"egaliseur.enregistrer", Phase::Tap, 0, ""}, now);
    eq.handle({"egaliseur.plat", Phase::Tap, 0, ""}, now);
    CHECK(settings.gain(3) == 0.0f);
    eq.handle({"egaliseur.lire", Phase::Tap, 0, ""}, now);
    CHECK(settings.gain(3) == 6.5f);
    eq.handle({"egaliseur.actif", Phase::Tap, 0, ""}, now);
    CHECK(!settings.enabled() && !eq.window(now).enabled);
    eq.handle({"egaliseur.styles", Phase::Tap, 0, ""}, now);
    CHECK(eq.window(now).choices.size() == static_cast<size_t>(cdp::kEqStyleCount));
    eq.handle({"egaliseur.style", Phase::Tap, 2, ""}, now);
    CHECK(settings.enabled() && settings.gains() == cdp::eqStyleGains(2) && eq.window(now).choices.empty());
    eq.handle({"fenetre.fermer", Phase::Tap, 0, ""}, now);
    CHECK(!eq.isOpen());
    std::filesystem::remove_all(directory);
}

// Explorateur de dossiers : pick() attend sur son fil pendant que l'hôte parcourt
void testFolders() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "cdp_test_folders";
    fs::remove_all(root);
    fs::create_directories(root / "Musique" / "Jazz");
    fs::create_directories(root / ".cache");
    FolderWindow folders({"LIEUX", "CHOISIR", "PARENT"}, {root, root / "absent"});
    const auto open = [&](std::optional<fs::path>& result) {
        std::thread thread([&] { result = folders.pick(""); });
        while (!folders.isOpen()) {
            std::this_thread::yield();
        }
        return thread;
    };
    const auto tap = [&](int index) { folders.handle({"fenetre.choisir", Phase::Tap, index, ""}); };
    std::optional<fs::path> result;
    std::thread thread = open(result);
    CHECK(folders.window().title == "LIEUX" && folders.window().items.size() == 1);
    tap(0);
    CHECK(folders.window().items.size() == 3);          // choisir, parent, Musique ; pas de dossier caché
    tap(2);
    tap(2);
    CHECK(folders.window().items.size() == 2);          // Jazz est vide
    folders.key("Backspace");
    CHECK(folders.window().items.size() == 3 && folders.window().selected == 2);
    tap(0);
    thread.join();
    CHECK(result && *result == root / "Musique" && !folders.isOpen());
    thread = open(result);
    folders.key("Escape");
    thread.join();
    CHECK(!result);
    thread = open(result);
    folders.shutdown();
    thread.join();
    CHECK(!result && !folders.pick(""));
    fs::remove_all(root);
}

// Ordre de lecture du CD : suite, tirage sans répétition, fin du disque, reprise
void testPlayOrder() {
    cdp::CdPlayOrder order(7);
    CHECK(order.next(1, 3, 1, false, false, true) == 2);
    CHECK(order.next(3, 3, 1, false, false, true) == 0);    // fin du disque
    CHECK(order.next(3, 3, 1, false, true, true) == 1);     // répétition
    CHECK(order.next(3, 3, 1, false, false, false) == 1);   // touche « suivant »
    CHECK(order.next(1, 3, -1, false, false, false) == 3);
    for (const bool repeat : {false, true}) {
        order.reset();
        std::set<int> heard{4};
        int track = 4;
        for (int i = 1; i < 10; ++i) {
            const int before = track;
            track = order.next(track, 10, 1, true, repeat, true);
            CHECK(track >= 1 && heard.insert(track).second);
            CHECK(order.next(track, 10, -1, true, repeat, false) == before);
        }
        const int after = order.next(track, 10, 1, true, repeat, true);
        CHECK(repeat ? after >= 1 && after != track : after == 0);
    }
    CHECK(order.next(1, 1, 1, true, true, true) == 1 && order.next(1, 0, 1, true, true, true) == 0);
}

int main() {
    testPlayOrder();
    testFolders();
    testEqualizer();
    testCommon();
    testRadio();
    testUsb();
    return TEST_RESULT();
}
