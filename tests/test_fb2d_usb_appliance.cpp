// Lecteur USB 2D de bout en bout (issue #34) : base et moteur réels dans un dossier d'état temporaire,
// sans clé ni réseau. Contacts sur l'image -> logique d'écran du lecteur, texte de l'afficheur et
// changement d'état de la façade composée.
// Exigences couvertes : #34 (lecteur USB en 2D)
#include "test_check.h"

#include "folder_browser.h"
#include "usb_appliance2d.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <thread>

using namespace fb2d;

namespace {

void click(UsbAppliance2d& app, const char* name) {
    const IRect r = app.commandRect(name);
    const float x = static_cast<float>(r.x + r.w / 2), y = static_cast<float>(r.y + r.h / 2);
    app.pointerDown(x, y);
    app.pointerUp(x, y);
}

// Un export (compact ou standard) : touches dans l'image, marche, texte de l'afficheur
bool run(const std::string& folder, const char* dumpPath) {
    UsbAppliance2d app([] {});
    std::string error;
    if (!app.load(folder, error)) {
        std::printf("images exportées absentes (%s) : essai ignoré\n", error.c_str());
        return false;
    }
    std::string switched;
    if (!app.start([&](const std::string& target) { switched = target; }, error)) {
        std::printf("services du lecteur USB indisponibles (%s) : essai ignoré\n", error.c_str());
        return false;
    }
    Canvas canvas;
    canvas.resize(app.width(), app.height());
    double now = 0;
    const auto step = [&] {
        now += 20;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        app.update(now);
        return app.render(canvas, now);
    };
    CHECK(step() == canvas.bounds());
    CHECK(!app.isOn());
    CHECK(step().empty());
    const Image rest = canvas.image();

    for (const char* name : {"previous", "play", "next", "stop", "source", "mute", "power", "shuffle", "repeat",
                             "navigate", "bluetooth", "eq"}) {
        const IRect r = app.commandRect(name);
        CHECK(!r.empty());
        CHECK(r.intersect(canvas.bounds()) == r);
        const float x = static_cast<float>(r.x + r.w / 2), y = static_cast<float>(r.y + r.h / 2);
        if (std::string(name) == "power") {
            CHECK(app.commandAt(x, y) == name);
        }
    }

    // Marche : l'afficheur s'allume (sans clé : « insérer une clé »)
    click(app, "power");
    for (int i = 0; i < 40 && !app.isOn(); ++i) {
        step();
    }
    CHECK(app.isOn());
    for (int i = 0; i < 10; ++i) {
        step();
    }
    CHECK(app.state().power);
    CHECK(canvas.image().rgba != rest.rgba);

    // Choix de la source : l'afficheur montre la liste (même texte que la 3D)
    click(app, "source");
    for (int i = 0; i < 10; ++i) {
        step();
    }
    std::printf("écran après la touche source : %d\n", static_cast<int>(app.state().screen));
    CHECK(app.state().screen != cdpusb::Screen::Standby);

    if (dumpPath) {
        const std::string file = std::string(dumpPath) + "/usb_" + std::to_string(app.width()) + ".png";
        stbi_write_png(file.c_str(), canvas.width(), canvas.height(), 4, canvas.image().rgba.data(),
                       canvas.width() * 4);
    }
    // Extinction par la touche marche
    click(app, "power");
    for (int i = 0; i < 20 && app.isOn(); ++i) {
        step();
    }
    CHECK(!app.isOn());
    app.disconnect();
    return true;
}

} // namespace

// Explorateur de dossiers : pick() attend, l'interface navigue puis valide ou abandonne
static void testBrowser() {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / "cdp_fb2d_browser";
    fs::remove_all(root);
    fs::create_directories(root / "Bravo" / "Interieur");
    fs::create_directories(root / "alpha");
    fs::create_directories(root / ".cache");
    std::ofstream(root / "fichier.txt") << "x";

    FolderBrowser browser(root);
    CHECK(!browser.active());
    std::optional<fs::path> result;
    std::thread worker([&] { result = browser.pick("titre"); });
    while (!browser.active()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    // Dossiers seuls, sans les cachés, sans les fichiers, triés sans tenir compte de la casse
    CHECK(browser.entries() == (std::vector<std::string>{"alpha", "Bravo"}));
    CHECK(browser.selected() == 0);
    browser.move(5);
    CHECK(browser.selected() == 1);
    browser.enter();
    CHECK(browser.current() == root / "Bravo");
    CHECK(browser.entries() == (std::vector<std::string>{"Interieur"}));
    browser.up();
    CHECK(browser.current() == root);
    CHECK(browser.selected() == 1);   // retombe sur le dossier quitté
    browser.enter();
    browser.choose();
    worker.join();
    CHECK(result && *result == root / "Bravo");
    CHECK(!browser.active());

    // Abandon, puis fermeture pendant l'attente
    std::optional<fs::path> second;
    std::thread again([&] { second = browser.pick("titre"); });
    while (!browser.active()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    browser.cancel();
    again.join();
    CHECK(!second);
    std::optional<fs::path> third = root;
    std::thread last([&] { third = browser.pick("titre"); });
    while (!browser.active()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    browser.shutdown();
    last.join();
    CHECK(!third);
    fs::remove_all(root);
}


int main() {
    testBrowser();
    const char* dump = std::getenv("FB2D_DUMP_USB");
    int ran = 0;
    ran += run(std::string(CDP_TEST_ROOT) + "/usb/champagne/paysage_pile/petit", dump) ? 1 : 0;
    ran += run(std::string(CDP_TEST_ROOT) + "/usb/champagne/paysage_16x9/petit", dump) ? 1 : 0;
    if (ran == 0) {
        return 77;
    }
    return TEST_RESULT();
}
