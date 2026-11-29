#include "core/player_engine.h"
#include "core/plugin_interface.h"
#include <dlfcn.h>
#include <iostream>
#include <atomic>
#include <chrono>
#include <thread>
#include <signal.h>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>  // For access()
#include <cstdlib>
#include <cerrno>
#include <dirent.h>
#include <fstream>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <linux/fb.h>
#include <sys/mman.h>
#include "src/runtime_log.h"

std::atomic<bool> g_running{true};

void signalHandler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        g_running = false;
    }
}

static std::string getUserCacheDir() {
    const char* home = getenv("HOME");
    if (!home || home[0] == '\0') {
        home = "/tmp";
    }
    return std::string(home) + "/.cache/interface-lcd";
}

static bool ensureDirExists(const std::string& path, mode_t mode) {
    struct stat st = {};
    if (stat(path.c_str(), &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    if (mkdir(path.c_str(), mode) == 0) {
        return true;
    }
    if (errno == EEXIST) {
        return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
    }
    return false;
}

static bool copyFileContents(const std::string& src, const std::string& dst) {
    std::ifstream in(src, std::ios::binary);
    if (!in.is_open()) {
        return false;
    }
    std::ofstream out(dst, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << in.rdbuf();
    return out.good();
}

static void moveLegacyCacheContents(const std::string& legacyDir, const std::string& newDir) {
    struct stat st = {};
    if (stat(legacyDir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        return;
    }

    DIR* dir = opendir(legacyDir.c_str());
    if (!dir) {
        return;
    }

    dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0) {
            continue;
        }
        const std::string srcPath = legacyDir + "/" + entry->d_name;
        const std::string dstPath = newDir + "/" + entry->d_name;

        if (stat(srcPath.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
            continue;
        }

        if (rename(srcPath.c_str(), dstPath.c_str()) != 0) {
            if (copyFileContents(srcPath, dstPath)) {
                unlink(srcPath.c_str());
            }
        }
    }

    closedir(dir);
}

void ensureCacheDirectory() {
    const std::string cacheParent = getUserCacheDir().substr(0, getUserCacheDir().rfind('/'));
    if (!ensureDirExists(cacheParent, 0755)) {
        runtime_log::warningf("Failed to create cache parent: %s", cacheParent.c_str());
        return;
    }

    const std::string cacheDir = getUserCacheDir();
    if (!ensureDirExists(cacheDir, 0755)) {
        runtime_log::warningf("Failed to create cache directory: %s", cacheDir.c_str());
        return;
    }

    moveLegacyCacheContents("./.cache", cacheDir);
}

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

int main(int argc, char* argv[]) {
    bool useFramebufferOutput = true;

    auto exitWithFramebufferClear = [&useFramebufferOutput](int code) {
        if (useFramebufferOutput) {
            clearFramebufferOnExit();
        }
        return code;
    };
    
    // Ensure cache directory exists
    ensureCacheDirectory();
    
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
    
    // Try multiple plugin locations in order of preference
    const char* pluginLocations[] = {
        "./build/plugins/player_champagne.so",    // Fresh local build output
        "./plugins/player_champagne.so",          // Build directory
        "./plugins/lcd_interface.so",             // Legacy name
        "/usr/local/lib/interface_lcd/plugins/player_champagne/player_champagne.so", // Installed subdir
        "/usr/local/lib/interface_lcd/plugins/player_champagne.so",  // Installed
        "/usr/local/lib/interface_lcd/plugins/lcd_interface.so"      // Installed legacy
    };
    
    for (const char* location : pluginLocations) {
        if (access(location, F_OK) == 0) {
            pluginPath = location;
            break;
        }
    }
    
    // Fallback to default if none found
    if (!pluginPath) {
        pluginPath = "./build/plugins/player_champagne.so";
    }
    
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
        } else if (strcmp(argv[i], "--help") == 0) {
            showHelp = true;
        }
    }

    useFramebufferOutput = (strcmp(interfaceType, "sdl2") != 0 && strcmp(interfaceType, "sdl") != 0);

    if (showHelp) {
        std::cout << "Usage: cdplayer [options]\n"
                  << "  --device <path>         CD device (default: /dev/cdrom)\n"
                  << "  --plugin <path>         Plugin .so path\n"
                  << "  --touchscreen <path>    Touchscreen device path\n"
                  << "  --mouse                 Force mouse input mode\n"
                  << "  --interface <type>      framebuffer (default) or sdl2\n"
                  << "  --fullscreen            SDL2: start in fullscreen mode (toggle with F)\n"
                  << "  --debug-fps             SDL2: show FPS counter in debug output\n"
                  << "  -v, --verbose           Enable verbose output\n";
        return exitWithFramebufferClear(0);
    }
    
    // Setup signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    if (forceMouse) {
        setenv("INTERFACE_LCD_FORCE_MOUSE", "1", 1);
    }

    if (touchscreenDevice) {
        setenv("INTERFACE_LCD_TOUCHSCREEN_DEVICE", touchscreenDevice, 1);
    }

    setenv("INTERFACE_LCD_VERBOSE", verbose ? "1" : "0", 1);
    setenv("INTERFACE_LCD_RENDERER", interfaceType, 1);

    if (fullscreen) {
        setenv("INTERFACE_LCD_FULLSCREEN", "1", 1);
    }
    if (debugFps) {
        setenv("INTERFACE_LCD_DEBUG_FPS", "1", 1);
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
    
    // Load interface plugin
    void* pluginHandle = dlopen(pluginPath, RTLD_LAZY);
    if (!pluginHandle) {
        runtime_log::errorf("Failed to load plugin: %s", dlerror());
        engine.stop();
        return exitWithFramebufferClear(1);
    }
    
    // Get plugin factory functions
    auto createPlugin = (CreatePluginFunc)dlsym(pluginHandle, "createPlugin");
    auto destroyPlugin = (DestroyPluginFunc)dlsym(pluginHandle, "destroyPlugin");
    
    if (!createPlugin || !destroyPlugin) {
        runtime_log::errorf("Plugin does not export required functions");
        dlclose(pluginHandle);
        engine.stop();
        return exitWithFramebufferClear(1);
    }
    
    // Create and initialize plugin
    IInterfacePlugin* plugin = createPlugin();
    if (!plugin) {
        runtime_log::errorf("Failed to create plugin instance");
        dlclose(pluginHandle);
        engine.stop();
        return exitWithFramebufferClear(1);
    }


    if (!plugin->initialize(&engine)) {
        runtime_log::errorf("Failed to initialize plugin");
        destroyPlugin(plugin);
        dlclose(pluginHandle);
        engine.stop();
        return exitWithFramebufferClear(1);
    }

    // Main loop
    auto lastTime = std::chrono::steady_clock::now();
    
    while (g_running && plugin->isRunning()) {
        auto currentTime = std::chrono::steady_clock::now();
        float deltaTime = std::chrono::duration<float>(currentTime - lastTime).count();
        lastTime = currentTime;
        
        // Update player engine (sends periodic display updates)
        engine.update(deltaTime);
        
        // Update plugin
        plugin->update(deltaTime);
        
        // Sleep to limit CPU usage (60 FPS)
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    
    // Cleanup
    plugin->shutdown();
    destroyPlugin(plugin);
    dlclose(pluginHandle);
    

    engine.stop();
    
    return exitWithFramebufferClear(0);
}
