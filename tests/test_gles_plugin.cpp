// Test d'intégration du plugin 3D chargé comme par cdplayer : des événements
// SDL (souris, tactile, clavier) sont injectés dans sa boucle, et les commandes
// reçues par le moteur factice sont vérifiées. SDL3 est une bibliothèque
// partagée : le test et le plugin utilisent la même file d'événements.
// Code 77 : l'interface 3D ne peut pas démarrer (test ignoré).

#include "plugins/common/gles_core/ui_settings.h"
#include "../core/platform_env.h"
#include "../core/platform_paths.h"
#include "../core/plugin_interface.h"
#include "../core/plugin_loader.h"
#include "../plugins/common/gles_core/camera.h"
#include "../plugins/player_champagne_gles/core/popup_layout.h"
#include "gles_test_data.h"
#include "test_check.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <mutex>
#include <string>
#include <thread>

using namespace cdp3d;

namespace {

class RecordingEngine : public IPlayerEngine {
public:
    void executeCommand(char cmd) override {
        std::lock_guard<std::mutex> lock(mutex_);
        commands_ += cmd;
    }
    bool isCDInitialized() const override { return true; }
    bool isPlaying() const override { return false; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 0; }
    void setEventCallback(std::function<void(const PlayerEvent&)> callback) override {
        std::lock_guard<std::mutex> lock(mutex_);
        callback_ = std::move(callback);
    }
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    std::vector<int> getSpectrumLevels() override { return std::vector<int>(16, 6); }
    void selectBluetoothDevice(int index) override { selected = index; }
    void enterStandby() override { ++standbys; }
    void releaseAudio() override { ++releases; }
    std::atomic<int> standbys{0};
    std::atomic<int> releases{0};
    unsigned capabilities() const override { return CAP_BLUETOOTH | CAP_IR | CAP_CD | CAP_AUDIO; }

    std::string take() {
        std::lock_guard<std::mutex> lock(mutex_);
        std::string out;
        out.swap(commands_);
        return out;
    }
    void emit(const PlayerEvent& event) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (callback_) {
            callback_(event);
        }
    }

    std::atomic<int> selected{-1};

private:
    std::mutex mutex_;
    std::string commands_;
    std::function<void(const PlayerEvent&)> callback_;
};

void push(SDL_Event event) {
    event.common.timestamp = SDL_GetTicksNS();
    SDL_PushEvent(&event);
}

void mouse(Uint32 type, Point at) {
    SDL_Event event{};
    event.type = type;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.which = 1;
    event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.x = at.x;
    event.button.y = at.y;
    push(event);
}

// Coordonnées tactiles normalisées, pour une fenêtre au rapport de la scène
void finger(Uint32 type, Point at) {
    SDL_Event event{};
    event.type = type;
    event.tfinger.fingerID = 1;
    event.tfinger.x = at.x / kSceneWidth;
    event.tfinger.y = at.y / kSceneHeight;
    push(event);
}

void key(SDL_Keycode code, SDL_Keymod modifiers = SDL_KMOD_NONE) {
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.key = code;
    event.key.mod = modifiers;
    event.key.down = true;
    push(event);
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::fprintf(stderr, "usage : test_gles_plugin <player_champagne_gles>\n");
        return 2;
    }
    // Forcée : ni mesure de démarrage ni refus d'un rendu logiciel
    cdp::setEnv("CDPLAT_IN3D_UI", "3d");
    cdp::setEnv("CDPLAT_IN3D_SYSTEM_VOLUME", "0");   // les clics ne règlent pas la machine
    // Ni le cache de l'utilisateur ni Internet : états dans un dossier temporaire
    // et annuaire sur un port fermé de la machine
    const std::filesystem::path state =
        std::filesystem::temp_directory_path() / "cdplat-test-plugin";
    std::filesystem::remove_all(state);
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", cdp::pathToUtf8(state).c_str());
    cdp::setEnv("CDPLAT_IN3D_RADIO_SERVER", "http://127.0.0.1:9");
    cdp::setEnv("CDPLAT_IN3D_RADIO_FACADE", "1");

    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readResources(), layout, config, error));
    const PopupLayouts popups(layout);
    const Camera camera(config.camera);
    const auto button = [&](const char* name) {
        const Rect& r = layout.button(name)->rect;
        return Point{r.cx(), r.cy()};
    };

    cdp::PluginLibrary library;
    if (!library.open(cdp::pathFromUtf8(argv[1]))) {
        std::fprintf(stderr, "%s\n", library.error().c_str());
        return 1;
    }
    auto create = reinterpret_cast<CreatePluginFunc>(library.symbol("createPlugin"));
    auto destroy = reinterpret_cast<DestroyPluginFunc>(library.symbol("destroyPlugin"));
    CHECK(create && destroy);
    if (!create || !destroy) {
        return 1;
    }

    RecordingEngine engine;
    IInterfacePlugin* plugin = create();
    if (!plugin->initialize(&engine)) {
        std::fprintf(stderr, "IGNORE : interface 3D indisponible\n");
        destroy(plugin);
        return 77;
    }
    CHECK(plugin->wantsMainThread());

    std::atomic<bool> finished{false};
    std::thread script([&] {
        const auto run = [&](int milliseconds) {
            for (int spent = 0; spent < milliseconds; spent += 16) {
                plugin->update(0.016f);
                std::this_thread::sleep_for(std::chrono::milliseconds(16));
            }
        };
        // Attend la commande, au plus 7 s : la détection suit l'animation du tiroir
        const auto expect = [&](const std::string& wanted, const char* step) {
            std::string received;
            for (int i = 0; i < 70 && received.size() < wanted.size(); ++i) {
                run(100);
                received += engine.take();
            }
            if (received != wanted) {
                std::fprintf(stderr, "%s : commandes '%s', attendu '%s'\n", step,
                             received.c_str(), wanted.c_str());
                ++g_testFailures;
            }
        };
        const auto tap = [&](Point at) {
            mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, at);
            run(80);
            mouse(SDL_EVENT_MOUSE_BUTTON_UP, at);
            run(80);
        };

        run(500);
        engine.take();

        // Éteint : seuls les boutons activés répondent
        tap(button("play"));
        run(300);
        CHECK(engine.take().empty());

        tap(button("power"));
        expect("d", "mise sous tension : detection du disque");
        // Pendant la séquence (4,4 s, plus l'attente d'une pochette), les
        // contacts sont ignorés
        tap(button("stop"));
        CHECK(engine.take().empty());
        run(8500);
        engine.take();

        // Écran tactile : la commande part à l'appui
        finger(SDL_EVENT_FINGER_DOWN, button("next"));
        expect("n", "appui tactile sur next");
        finger(SDL_EVENT_FINGER_UP, button("next"));
        run(100);

        tap(button("stop"));
        expect("s", "stop a la souris");

        key(SDLK_SPACE);
        expect("p", "touche espace");
        key(SDLK_E);
        expect("e", "touche E");
        tap({500, 25});           // zone vide
        run(300);
        CHECK(engine.take().empty());

        // Bluetooth : un appui court ouvre la liste des sorties
        tap(button("bluetooth"));
        expect("O", "recherche des sorties Bluetooth");
        PlayerEvent list{PlayerEvent::BLUETOOTH_DEVICE_LIST, 0, true, ""};
        list.bluetoothDevices = {{"Enceinte", "AA:01", true, false},
                                 {"Casque", "AA:02", true, false}};
        engine.emit(list);
        run(600);                 // ouverture et garde de 250 ms
        // La sélection (élément 0) est au centre : la ligne suivante est l'élément 1
        const Rect& line = popups.bt.lines[popups.bt.lines.size() / 2 + 1];
        tap(camera.project({line.cx(), line.cy()}, cdp3d::sceneConstants().popupZ));
        run(300);
        CHECK(engine.selected == 1);
        key(SDLK_ESCAPE);
        run(600);
        engine.take();

#if CDP_TEST_HAS_RADIO
        // Bascule vers le tuner : les touches ne vont plus au lecteur de CD
        const auto source = [&] {
            std::ifstream in(state / "source.json");
            std::ostringstream content;
            content << in.rdbuf();
            return content.str();
        };
        const int standbys = engine.standbys;
        tap(button("tuner"));
        run(800);
        // Pendant l'animation de mini-chaîne, les contacts sont ignorés
        tap({82, 78});                // (la touche CD de la façade 1 du tuner)
        run(3000);
        CHECK(source().find("radio") != std::string::npos);
        CHECK(engine.standbys == standbys + 1 && engine.releases == 1);
        engine.take();
        key(SDLK_SPACE);
        key(SDLK_E);
        run(500);
        CHECK(engine.take().empty());

        // Retour par la touche CD de la façade 1 : mise sous tension du lecteur
        tap({82, 78});
        run(1000);
        CHECK(source().find("\"cd\"") != std::string::npos);
        expect("d", "retour au lecteur de CD : detection du disque");
        run(8500);
        engine.take();
        // Ctrl+Tab bascule aussi
        key(SDLK_TAB, SDL_KMOD_LCTRL);
        run(3500);
        CHECK(source().find("radio") != std::string::npos);
        CHECK(engine.releases == 2);
#endif

        key(SDLK_Q, SDL_KMOD_LCTRL);   // quitte
        run(1500);
        finished = true;
        plugin->requestStop();    // sans effet si Ctrl+Q a déjà arrêté la boucle
    });

    const auto start = std::chrono::steady_clock::now();
    const int code = plugin->runMainThread();
    // La boucle doit s'être arrêtée sur Ctrl+Q, avant la fin du scénario
    CHECK(code == 0);
    CHECK(!finished);
    std::printf("boucle arretee apres %.1f s\n",
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    script.join();
    engine.setEventCallback(nullptr);
    plugin->shutdown();
    destroy(plugin);
    return TEST_RESULT();
}
