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
#include <iostream>
#include <string>
#include <thread>
#if CDP_OS_WINDOWS
#include <windows.h>
#endif
#ifndef _WIN32
#include <unistd.h>
#include <cstdlib>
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

// Charge l'interface, l'exécute puis la libère ; rend le code de retour du programme
static int runPlugin(PlayerEngine& engine, const std::filesystem::path& pluginFile) {
    // La bibliothèque doit survivre au plugin
    cdp::PluginLibrary library;
    if (!library.open(pluginFile)) {
        runtime_log::errorf("Failed to load plugin: %s", library.error().c_str());
        std::cerr << "Failed to load plugin " << cdp::pathToUtf8(pluginFile)
                  << ": " << library.error() << "\n";
        return 1;
    }

    // Get plugin factory functions
    auto createPlugin = reinterpret_cast<CreatePluginFunc>(library.symbol("createPlugin"));
    auto destroyPlugin = reinterpret_cast<DestroyPluginFunc>(library.symbol("destroyPlugin"));
    if (!createPlugin || !destroyPlugin) {
        runtime_log::errorf("Plugin does not export required functions");
        return 1;
    }

    // Create and initialize plugin
    IInterfacePlugin* plugin = createPlugin();
    if (!plugin) {
        runtime_log::errorf("Failed to create plugin instance");
        return 1;
    }

    // Le moteur garde un callback et parfois un analyseur de spectre qui
    // appartiennent au plugin : oublier le callback avant de détruire le plugin
    // puis de décharger sa bibliothèque
    if (!plugin->initialize(&engine)) {
        runtime_log::errorf("Failed to initialize plugin %s",
                            cdp::pathToUtf8(pluginFile.stem()).c_str());
        engine.setEventCallback(nullptr);
        destroyPlugin(plugin);
        const auto exitCode = reinterpret_cast<PluginExitCodeFunc>(library.symbol("pluginExitCode"));
        return exitCode ? exitCode() : 1;
    }

    // Main loop
    if (plugin->wantsMainThread()) {
        // La boucle graphique occupe ce thread ; les mises à jour vont ailleurs
        std::thread updates([&engine, plugin]() {
            updateLoop(engine, *plugin);
            plugin->requestStop();
        });
        plugin->runMainThread();
        updates.join();
    } else {
        updateLoop(engine, *plugin);
    }

    // Cleanup
    engine.stop();
    engine.setEventCallback(nullptr);
    plugin->shutdown();
    destroyPlugin(plugin);
    const auto exitCode = reinterpret_cast<PluginExitCodeFunc>(library.symbol("pluginExitCode"));
    return exitCode && exitCode() == kPluginRestartCode ? kPluginRestartCode : 0;
}

int main(int argc, char* argv[]) {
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
    const char* sourceOption = nullptr;
    const char* uiSourceOption = nullptr;
    const char* screenshot = nullptr;
    bool verbose = false;
    bool fullscreen = false;
    bool showHelp = false;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--device") == 0 && i + 1 < argc) {
            device = argv[++i];
        } else if (strcmp(argv[i], "--plugin") == 0 && i + 1 < argc) {
            pluginPath = argv[++i];
        } else if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) {
            verbose = true;
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            fullscreen = true;
        } else if (strcmp(argv[i], "--source") == 0 && i + 1 < argc) {
            sourceOption = argv[++i];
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
        } else if (strcmp(argv[i], "--help") == 0) {
            showHelp = true;
        }
    }

    if (uiSourceOption) {
        std::error_code sourceError;
        if (!std::filesystem::is_directory(cdp::pathFromUtf8(uiSourceOption), sourceError)) {
            std::cerr << "--ui-source : dossier introuvable (" << uiSourceOption << ")\n";
            return 2;
        }
        cdp::setEnv("CDPLAT_IN3D_UI_SOURCE", uiSourceOption);
    }
    if (sourceOption && strcmp(sourceOption, "cd") != 0 && strcmp(sourceOption, "radio") != 0 &&
        strcmp(sourceOption, "usb") != 0) {
        std::cerr << "--source : cd, radio ou usb attendu (recu : " << sourceOption << ")\n";
        return 2;
    }

    const std::filesystem::path pluginFile =
        pluginPath ? cdp::pathFromUtf8(pluginPath) : cdp::findPlugin("interface_unifiee");

    if (showHelp) {
        std::cout << "Usage: cdplayer [options]\n"
                  << "  --device <path>         CD device (default: /dev/cdrom)\n"
                  << "  --source <cd|radio|usb> Appliance shown at startup\n"
                  << "  --lang <code>           Interface language (fr, en); then CDPLAT_IN3D_LANG, install setting, system\n"
                  << "  --fullscreen            Start in fullscreen mode\n"
                  << "  --screenshot <file>     Save a PNG of the interface and quit\n"
                  << "  --ui-source <folder>    Read shared interface files from a source folder (development)\n"
                  << "  --plugin <path>         Plugin path (.so / .dll)\n"
                  << "  -v, --verbose           Enable verbose output\n";
        return 0;
    }

    // Setup signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
#if CDP_OS_WINDOWS
    SetConsoleCtrlHandler(consoleHandler, TRUE);
#endif
    if (sourceOption) {
        cdp::setEnv("CDPLAT_IN3D_SOURCE", sourceOption);
    }
    if (screenshot) {
        cdp::setEnv("CDPLAT_IN3D_SCREENSHOT", screenshot);
    }
    cdp::setEnv("CDPLAT_IN3D_VERBOSE", verbose ? "1" : "0");
    if (fullscreen) {
        cdp::setEnv("CDPLAT_IN3D_FULLSCREEN", "1");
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
        return 1;
    }
    
    const int result = runPlugin(engine, pluginFile);

    engine.stop();
    engine.setEventCallback(nullptr);
    if (result == kPluginRestartCode) {
#ifndef _WIN32
        // Sans lanceur qui relance le programme (Raspberry), il se relance lui-même
        if (!std::getenv("CDPLAT_IN3D_RESPAWN")) {
            execv("/proc/self/exe", argv);
            runtime_log::errorf("Relance du programme impossible");
        }
#endif
        return 0;
    }
    return result;
}
