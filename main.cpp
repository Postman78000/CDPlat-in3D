#include "core/platform.h"
#include "core/platform_env.h"
#include "core/platform_paths.h"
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
        } else if (strcmp(argv[i], "--help") == 0) {
            showHelp = true;
        }
    }

    const std::filesystem::path pluginFile = pluginPath
        ? cdp::pathFromUtf8(pluginPath)
        : cdp::findPlugin("player_champagne_web");

    // Le framebuffer n'est effacé en sortie que pour l'ancien plugin LCD
    useFramebufferOutput = cdp::pathToUtf8(pluginFile.stem()) == "player_champagne" &&
                           strcmp(interfaceType, "sdl2") != 0 && strcmp(interfaceType, "sdl") != 0;

    if (showHelp) {
        std::cout << "Usage: cdplayer [options]\n"
                  << "  --device <path>         CD device (default: /dev/cdrom)\n"
                  << "  --plugin <path>         Plugin path (.so / .dll)\n"
                  << "  --webroot <dir>         Web interface directory\n"
                  << "  --touchscreen <path>    Legacy plugin: touchscreen device path\n"
                  << "  --mouse                 Legacy plugin: force mouse input\n"
                  << "  --interface <type>      Legacy plugin: framebuffer or sdl2\n"
                  << "  --fullscreen            Start in fullscreen mode (toggle with F)\n"
                  << "  --debug-fps             SDL2: show FPS counter in debug output\n"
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
        cdp::setEnv("INTERFACE_LCD_WEBROOT", webRoot);
    }
    
    if (forceMouse) {
        cdp::setEnv("INTERFACE_LCD_FORCE_MOUSE", "1");
    }

    if (touchscreenDevice) {
        cdp::setEnv("INTERFACE_LCD_TOUCHSCREEN_DEVICE", touchscreenDevice);
    }

    cdp::setEnv("INTERFACE_LCD_VERBOSE", verbose ? "1" : "0");
    cdp::setEnv("INTERFACE_LCD_RENDERER", interfaceType);

    if (fullscreen) {
        cdp::setEnv("INTERFACE_LCD_FULLSCREEN", "1");
    }
    if (debugFps) {
        cdp::setEnv("INTERFACE_LCD_DEBUG_FPS", "1");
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
    
    // Load interface plugin (la bibliothèque doit survivre au plugin)
    cdp::PluginLibrary library;
    if (!library.open(pluginFile)) {
        runtime_log::errorf("Failed to load plugin: %s", library.error().c_str());
        std::cerr << "Failed to load plugin " << cdp::pathToUtf8(pluginFile)
                  << ": " << library.error() << "\n";
        engine.stop();
        return exitWithFramebufferClear(1);
    }

    // Get plugin factory functions
    auto createPlugin = reinterpret_cast<CreatePluginFunc>(library.symbol("createPlugin"));
    auto destroyPlugin = reinterpret_cast<DestroyPluginFunc>(library.symbol("destroyPlugin"));
    
    if (!createPlugin || !destroyPlugin) {
        runtime_log::errorf("Plugin does not export required functions");
        engine.stop();
        return exitWithFramebufferClear(1);
    }
    
    // Create and initialize plugin
    IInterfacePlugin* plugin = createPlugin();
    if (!plugin) {
        runtime_log::errorf("Failed to create plugin instance");
        engine.stop();
        return exitWithFramebufferClear(1);
    }


    // Le moteur garde un callback et parfois un analyseur de spectre qui
    // appartiennent au plugin : l'arrêter et oublier le callback avant de
    // détruire le plugin puis de décharger sa bibliothèque
    auto releaseEngine = [&engine]() {
        engine.stop();
        engine.setEventCallback(nullptr);
    };

    if (!plugin->initialize(&engine)) {
        runtime_log::errorf("Failed to initialize plugin");
        releaseEngine();
        destroyPlugin(plugin);
        return exitWithFramebufferClear(1);
    }

    // Main loop
    if (plugin->wantsMainThread()) {
        // La boucle graphique occupe ce thread ; les mises à jour vont ailleurs
        std::thread updates([&engine, plugin]() {
            updateLoop(engine, *plugin);
            plugin->requestStop();
        });
        plugin->runMainThread();
        g_running = false;
        updates.join();
    } else {
        updateLoop(engine, *plugin);
    }

    // Cleanup
    releaseEngine();
    plugin->shutdown();
    destroyPlugin(plugin);

    return exitWithFramebufferClear(0);
}
