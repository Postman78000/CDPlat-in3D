#include "core/display_settings.h"
#include "core/platform.h"
#include "core/platform_env.h"
#include "core/platform_paths.h"
#include <filesystem>
#include "core/player_engine.h"
#include "core/plugin_interface.h"
#include "core/plugin_loader.h"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <initializer_list>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#if CDP_OS_LINUX
#include <fcntl.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
#if CDP_OS_WINDOWS
#include <windows.h>
#endif
#include "src/runtime_log.h"

std::atomic<bool> g_running{true};

void signalHandler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        g_running = false;
    }
}

#if CDP_OS_WINDOWS
static BOOL WINAPI consoleHandler(DWORD) {
    g_running = false;
    return TRUE;
}
#endif

// Boucle de mise à jour du moteur et de l'interface (environ 60 Hz)
static void updateLoop(PlayerEngine& engine, IInterfacePlugin& plugin) {
    auto lastTime = std::chrono::steady_clock::now();
    while (g_running && plugin.isRunning()) {
        const auto currentTime = std::chrono::steady_clock::now();
        const float deltaTime = std::chrono::duration<float>(currentTime - lastTime).count();
        lastTime = currentTime;

        engine.update(deltaTime);   // événements périodiques de lecture
        plugin.update(deltaTime);

        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}

enum class PluginResult {
    Done,       // fin normale
    Failed,     // chargement ou initialisation impossible
    Fallback    // l'interface demande à être remplacée (périphérique graphique perdu)
};

// Charge une interface, l'exécute puis la libère. Le moteur reste démarré après
// un échec, pour que l'interface de repli puisse prendre le relais.
static PluginResult runPlugin(PlayerEngine& engine, const std::filesystem::path& pluginFile) {
    // La bibliothèque doit survivre au plugin
    cdp::PluginLibrary library;
    if (!library.open(pluginFile)) {
        runtime_log::errorf("Failed to load plugin: %s", library.error().c_str());
        std::cerr << "Failed to load plugin " << cdp::pathToUtf8(pluginFile)
                  << ": " << library.error() << "\n";
        return PluginResult::Failed;
    }

    // Get plugin factory functions
    auto createPlugin = reinterpret_cast<CreatePluginFunc>(library.symbol("createPlugin"));
    auto destroyPlugin = reinterpret_cast<DestroyPluginFunc>(library.symbol("destroyPlugin"));
    if (!createPlugin || !destroyPlugin) {
        runtime_log::errorf("Plugin does not export required functions");
        return PluginResult::Failed;
    }

    // Create and initialize plugin
    IInterfacePlugin* plugin = createPlugin();
    if (!plugin) {
        runtime_log::errorf("Failed to create plugin instance");
        return PluginResult::Failed;
    }

    // Le moteur garde un callback et parfois un analyseur de spectre qui
    // appartiennent au plugin : oublier le callback avant de détruire le plugin
    // puis de décharger sa bibliothèque
    if (!plugin->initialize(&engine)) {
        runtime_log::errorf("Failed to initialize plugin %s",
                            cdp::pathToUtf8(pluginFile.stem()).c_str());
        engine.setEventCallback(nullptr);
        destroyPlugin(plugin);
        return PluginResult::Failed;
    }

    // Main loop
    int exitCode = 0;
    if (plugin->wantsMainThread()) {
        // La boucle graphique occupe ce thread ; les mises à jour vont ailleurs
        std::thread updates([&engine, plugin]() {
            updateLoop(engine, *plugin);
            plugin->requestStop();
        });
        exitCode = plugin->runMainThread();
        updates.join();
    } else {
        updateLoop(engine, *plugin);
    }
    const bool fallback = exitCode == 2 && g_running;

    // Cleanup
    if (!fallback) {
        engine.stop();
    }
    engine.setEventCallback(nullptr);
    plugin->shutdown();
    destroyPlugin(plugin);

    return fallback ? PluginResult::Fallback : PluginResult::Done;
}

#if CDP_OS_LINUX
static void clearFramebufferOnExit(const char* device = "/dev/fb0") {
    int fbFd = open(device, O_RDWR);
    if (fbFd < 0) {
        return;
    }

    fb_var_screeninfo vinfo{};
    fb_fix_screeninfo finfo{};
    if (ioctl(fbFd, FBIOGET_VSCREENINFO, &vinfo) != 0 ||
        ioctl(fbFd, FBIOGET_FSCREENINFO, &finfo) != 0) {
        close(fbFd);
        return;
    }

    const size_t screenSize = static_cast<size_t>(finfo.line_length) * vinfo.yres;
    void* fbMem = mmap(nullptr, screenSize, PROT_READ | PROT_WRITE, MAP_SHARED, fbFd, 0);
    if (fbMem == MAP_FAILED) {
        close(fbFd);
        return;
    }

    std::memset(fbMem, 0, screenSize);
    msync(fbMem, screenSize, MS_SYNC);
    munmap(fbMem, screenSize);
    close(fbFd);
}
#endif

int main(int argc, char* argv[]) {
    bool useFramebufferOutput = true;

    auto exitWithFramebufferClear = [&useFramebufferOutput](int code) {
#if CDP_OS_LINUX
        if (useFramebufferOutput) {
            clearFramebufferOnExit();
        }
#endif
        return code;
    };
    
    // Regroupe les anciens caches dans le répertoire unique (à faire avant le moteur)
    cdp::migrateLegacyCaches();

    // Cache prêt dès le premier lancement, avant l'identification d'un CD
    std::string cacheError;
    if (cdp::ensureCacheDir(cacheError)) {
        runtime_log::infof("Cache : %s", cdp::pathToUtf8(cdp::cacheDir()).c_str());
        runtime_log::infof("Base de données : %s", cdp::pathToUtf8(cdp::userDbFile()).c_str());
    } else {
        // Sans dossier inscriptible, le journal peut lui aussi être indisponible
        runtime_log::errorf("%s", cacheError.c_str());
        std::cerr << cacheError << "\n";
    }
    
    // Parse arguments
    const char* device = "/dev/cdrom";
    const char* pluginPath = nullptr;
    const char* touchscreenDevice = nullptr;
    bool verbose = false;
    bool forceMouse = false;
    const char* interfaceType = "framebuffer";
    bool fullscreen = false;
    bool debugFps = false;
    bool showHelp = false;
    const char* webRoot = nullptr;
    const char* uiOption = nullptr;
    const char* qualityOption = nullptr;
    const char* uiSourceOption = nullptr;
    const char* finishOption = nullptr;
    const char* resolutionOption = nullptr;
    const char* orientationOption = nullptr;
    const char* imagesOption = nullptr;
    const char* sourceOption = nullptr;
    const char* screenOption = nullptr;
    const char* handOption = nullptr;
    const char* radioFacadeOption = nullptr;
    const char* radioFinishOption = nullptr;
    const char* screenshot = nullptr;
    bool reduceMotion = false;
    
    
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) {
            device = argv[++i];
        } else if (strcmp(argv[i], "--plugin") == 0 && i + 1 < argc) {
            pluginPath = argv[++i];
        } else if (strcmp(argv[i], "--touchscreen") == 0 && i + 1 < argc) {
            touchscreenDevice = argv[++i];
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "--mouse") == 0) {
            forceMouse = true;
        } else if (strcmp(argv[i], "--interface") == 0 && i + 1 < argc) {
            interfaceType = argv[++i];
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            fullscreen = true;
        } else if (strcmp(argv[i], "--debug-fps") == 0) {
            debugFps = true;
        } else if (strcmp(argv[i], "--webroot") == 0 && i + 1 < argc) {
            webRoot = argv[++i];
        } else if (strcmp(argv[i], "--ui") == 0 && i + 1 < argc) {
            uiOption = argv[++i];
        } else if (strcmp(argv[i], "--finish") == 0 && i + 1 < argc) {
            finishOption = argv[++i];
        } else if (strcmp(argv[i], "--resolution") == 0 && i + 1 < argc) {
            resolutionOption = argv[++i];
        } else if (strcmp(argv[i], "--orientation") == 0 && i + 1 < argc) {
            orientationOption = argv[++i];
        } else if (strcmp(argv[i], "--images") == 0 && i + 1 < argc) {
            imagesOption = argv[++i];
        } else if (strcmp(argv[i], "--source") == 0 && i + 1 < argc) {
            sourceOption = argv[++i];
        } else if (strcmp(argv[i], "--ecran") == 0 && i + 1 < argc) {
            screenOption = argv[++i];
        } else if (strcmp(argv[i], "--main") == 0 && i + 1 < argc) {
            handOption = argv[++i];
        } else if (strcmp(argv[i], "--radio-facade") == 0 && i + 1 < argc) {
            radioFacadeOption = argv[++i];
        } else if (strcmp(argv[i], "--radio-finish") == 0 && i + 1 < argc) {
            radioFinishOption = argv[++i];
        } else if (strcmp(argv[i], "--quality") == 0 && i + 1 < argc) {
            qualityOption = argv[++i];
        } else if (strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            // Les modules chargés (plugins) ont leurs propres copies des bibliothèques : la langue
            // passe par l'environnement, que tous lisent (--lang l'emporte sur la variable)
            cdp::setEnv("CDPLAT_IN3D_LANG", argv[++i]);
        } else if (strcmp(argv[i], "--ui-source") == 0 && i + 1 < argc) {
            // Dossier source de l'interface (développement) : lu à la place du pack, rechargé
            // à chaud (EF-LOAD-07). Passe par l'environnement, comme --lang
            uiSourceOption = argv[++i];
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshot = argv[++i];
        } else if (strcmp(argv[i], "--reduce-motion") == 0) {
            reduceMotion = true;
        } else if (strcmp(argv[i], "--help") == 0) {
            showHelp = true;
        }
    }

    // --ui l'emporte sur la variable CDPLAT_IN3D_UI
    const char* uiVariable = std::getenv("CDPLAT_IN3D_UI");
    std::string ui = uiOption ? uiOption : (uiVariable && uiVariable[0] ? uiVariable : "auto");
    if (ui != "auto" && ui != "3d" && ui != "2d") {
        std::cerr << "--ui : auto, 3d ou 2d attendu (recu : " << ui << ")\n";
        return 2;
    }

    if (uiSourceOption) {
        std::error_code sourceError;
        if (!std::filesystem::is_directory(cdp::pathFromUtf8(uiSourceOption), sourceError)) {
            std::cerr << "--ui-source : dossier introuvable (" << uiSourceOption << ")\n";
            return 2;
        }
        cdp::setEnv("CDPLAT_IN3D_UI_SOURCE", uiSourceOption);
    }

    if (orientationOption && strcmp(orientationOption, "paysage") != 0 &&
        strcmp(orientationOption, "portrait") != 0) {
        std::cerr << "--orientation : paysage ou portrait attendu (recu : " << orientationOption << ")\n";
        return 2;
    }
    if (finishOption && strcmp(finishOption, "champagne") != 0 &&
        strcmp(finishOption, "argent") != 0 && strcmp(finishOption, "noir") != 0 &&
        strcmp(finishOption, "acajou") != 0) {
        std::cerr << "--finish : champagne, argent, noir ou acajou attendu (recu : " << finishOption
                  << ")\n";
        return 2;
    }

    const auto oneOf = [](const char* value, std::initializer_list<const char*> allowed) {
        for (const char* name : allowed) {
            if (strcmp(value, name) == 0) {
                return true;
            }
        }
        return false;
    };
    if (sourceOption && !oneOf(sourceOption, {"cd", "radio", "usb"})) {
        std::cerr << "--source : cd, radio ou usb attendu (recu : " << sourceOption << ")\n";
        return 2;
    }
    {
        cdp::ScreenType screen;
        cdp::Hand hand;
        if (screenOption && !cdp::parseScreenType(screenOption, screen)) {
            std::cerr << "--ecran : 4-3, 16-9 ou 16-10 attendu (recu : " << screenOption << ")\n";
            return 2;
        }
        if (handOption && !cdp::parseHand(handOption, hand)) {
            std::cerr << "--main : droite ou gauche attendu (recu : " << handOption << ")\n";
            return 2;
        }
    }
    if (radioFacadeOption && !oneOf(radioFacadeOption, {"1", "2", "3"})) {
        std::cerr << "--radio-facade : 1, 2 ou 3 attendu (recu : " << radioFacadeOption << ")\n";
        return 2;
    }
    if (radioFinishOption && !oneOf(radioFinishOption, {"champagne", "argent", "noir", "acajou"})) {
        std::cerr << "--radio-finish : champagne, argent, noir ou acajou attendu (recu : "
                  << radioFinishOption << ")\n";
        return 2;
    }

    // Interfaces à essayer dans l'ordre. --plugin garde la priorité.
    std::vector<std::filesystem::path> pluginFiles;
    if (pluginPath) {
        pluginFiles.push_back(cdp::pathFromUtf8(pluginPath));
    } else {
        const std::filesystem::path gles = cdp::findPlugin("player_champagne_gles");
        const std::filesystem::path web = cdp::findPlugin("player_champagne_web");
        std::error_code ec;
        // Un build sans interface 3D passe directement à la 2D
        if (ui == "3d" || (ui == "auto" && std::filesystem::exists(gles, ec))) {
            pluginFiles.push_back(gles);
        }
        if (ui == "2d" || (ui == "auto" && (std::filesystem::exists(web, ec) ||
                                            pluginFiles.empty()))) {
            pluginFiles.push_back(web);
        }
    }

    // Le framebuffer n'est effacé en sortie que pour l'ancien plugin LCD
    useFramebufferOutput =
        pluginPath && cdp::pathToUtf8(pluginFiles.front().stem()) == "player_champagne" &&
        strcmp(interfaceType, "sdl2") != 0 && strcmp(interfaceType, "sdl") != 0;

    if (showHelp) {
        std::cout << "Usage: cdplayer [options]\n"
                  << "  --device <path>         CD device (default: /dev/cdrom)\n"
                  << "  --ui <auto|3d|2d>       3D interface, 2D (WebView), or 3D with 2D fallback\n"
                  << "  --quality <level>       3D quality: auto, low, medium, high\n"
                  << "  --finish <name>         CD front panel: champagne, argent, noir\n"
                  << "  --ui-source <folder>    Read the interface from a source folder (development), reloaded on change and with Ctrl+R'+bs+'n"
                  << "  --lang <code>           Interface language (fr, en); then CDPLAT_IN3D_LANG, install setting, system"
                  << "\n"
                  << "  --source <cd|radio|usb> Appliance shown at startup\n"
                  << "  --ecran <4-3|16-9|16-10> Screen type (16-9, 16-10: stack of 3 compact units)\n"
                  << "  --main <droite|gauche>  Controls left (droite) or right (gauche) of the displays\n"
                  << "  --radio-facade <1|2|3>  Tuner front panel\n"
                  << "  --radio-finish <name>   Tuner finish: champagne, argent, noir\n"
                  << "  --reduce-motion         3D: only keep the button press animation\n"
                  << "  --screenshot <file>     3D: save a PNG of the interface and quit\n"
                  << "  --plugin <path>         Plugin path (.so / .dll)\n"
                  << "  --webroot <dir>         Interface resources directory\n"
                  << "  --images <dir>          2D interface: folder of the images exported by export_2d\n"
                  << "  --resolution <WxH|name> 2D interface: definition (1920x1080, fhd...); default: the screen mode\n"
                  << "  --orientation <paysage|portrait> 2D interface: orientation; default: from the screen shape\n"
                  << "  --touchscreen <path>    Legacy plugin: touchscreen device path\n"
                  << "  --mouse                 Legacy plugin: force mouse input\n"
                  << "  --interface <type>      Legacy plugin: framebuffer or sdl2\n"
                  << "  --fullscreen            Start in fullscreen mode (toggle with F)\n"
                  << "  --debug-fps             Show frame statistics\n"
                  << "  -v, --verbose           Enable verbose output\n";
        return exitWithFramebufferClear(0);
    }
    
    // Setup signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
#if CDP_OS_WINDOWS
    SetConsoleCtrlHandler(consoleHandler, TRUE);
#endif
    if (webRoot) {
        cdp::setEnv("CDPLAT_IN3D_WEBROOT", webRoot);
    }
    
    cdp::setEnv("CDPLAT_IN3D_UI", ui.c_str());
    if (finishOption) {
        cdp::setEnv("CDPLAT_IN3D_FINISH", finishOption);
    }
    if (qualityOption) {
        cdp::setEnv("CDPLAT_IN3D_QUALITY", qualityOption);
    }
    if (sourceOption) {
        cdp::setEnv("CDPLAT_IN3D_SOURCE", sourceOption);
    }
    if (screenOption) {
        cdp::setEnv("CDPLAT_IN3D_ECRAN", screenOption);
    }
    if (handOption) {
        cdp::setEnv("CDPLAT_IN3D_MAIN", handOption);
    }
    if (radioFacadeOption) {
        cdp::setEnv("CDPLAT_IN3D_RADIO_FACADE", radioFacadeOption);
    }
    if (radioFinishOption) {
        cdp::setEnv("CDPLAT_IN3D_RADIO_FINISH", radioFinishOption);
    }
    if (resolutionOption) {
        cdp::setEnv("CDPLAT_IN3D_RESOLUTION", resolutionOption);
    }
    if (orientationOption) {
        cdp::setEnv("CDPLAT_IN3D_ORIENTATION", orientationOption);
    }
    if (imagesOption) {
        cdp::setEnv("CDPLAT_IN3D_FB2D_ASSETS", imagesOption);
    }
    if (reduceMotion) {
        cdp::setEnv("CDPLAT_IN3D_REDUCE_MOTION", "1");
    }
    if (screenshot) {
        cdp::setEnv("CDPLAT_IN3D_SCREENSHOT", screenshot);
    }

    if (forceMouse) {
        cdp::setEnv("CDPLAT_IN3D_FORCE_MOUSE", "1");
    }

    if (touchscreenDevice) {
        cdp::setEnv("CDPLAT_IN3D_TOUCHSCREEN_DEVICE", touchscreenDevice);
    }

    cdp::setEnv("CDPLAT_IN3D_VERBOSE", verbose ? "1" : "0");
    cdp::setEnv("CDPLAT_IN3D_RENDERER", interfaceType);

    if (fullscreen) {
        cdp::setEnv("CDPLAT_IN3D_FULLSCREEN", "1");
    }
    if (debugFps) {
        cdp::setEnv("CDPLAT_IN3D_DEBUG_FPS", "1");
    }

    // Create player engine
    PlayerEngine engine(device);
    
    // Enable verbose mode if requested
    if (verbose) {
        engine.setVerbose(true);
    }
    
    // Start engine thread
    if (!engine.start()) {
        runtime_log::errorf("Failed to start player engine");
        return exitWithFramebufferClear(1);
    }
    
    // Interface : la suivante de la liste prend le relais après un échec
    PluginResult result = PluginResult::Failed;
    for (size_t i = 0; i < pluginFiles.size() && g_running; ++i) {
        if (i > 0) {
            const std::string next = cdp::pathToUtf8(pluginFiles[i].stem());
            runtime_log::warningf("Repli sur l'interface %s", next.c_str());
            std::cerr << "Repli sur l'interface " << next << "\n";
        }
        result = runPlugin(engine, pluginFiles[i]);
        if (result == PluginResult::Done) {
            break;
        }
    }

    engine.stop();
    engine.setEventCallback(nullptr);
    if (result != PluginResult::Done) {
        return exitWithFramebufferClear(1);
    }

    return exitWithFramebufferClear(0);
}
