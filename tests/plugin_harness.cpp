#include "core/plugin_interface.h"

#include <dlfcn.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <vector>
#include <unistd.h>

class MockPlayerEngine : public IPlayerEngine {
public:
    void executeCommand(char cmd) override {
        lastCommand_ = cmd;
        commands_.push_back(cmd);
        std::cout << "[MockEngine] executeCommand('" << cmd << "')" << std::endl;
    }

    bool isCDInitialized() const override { return cdInitialized_; }
    bool isPlaying() const override { return isPlaying_; }
    bool isPaused() const override { return isPaused_; }
    int getCurrentTrack() const override { return currentTrack_; }

    void setEventCallback(std::function<void(const PlayerEvent&)> callback) override {
        eventCallback_ = std::move(callback);
    }

    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter* /*adapter*/) override {}

    void emitEvent(const PlayerEvent& event) {
        if (eventCallback_) {
            eventCallback_(event);
        }
    }

    void setPlaybackState(bool playing, bool paused, int track) {
        isPlaying_ = playing;
        isPaused_ = paused;
        currentTrack_ = track;
    }

    void setCdInitialized(bool value) { cdInitialized_ = value; }

private:
    std::function<void(const PlayerEvent&)> eventCallback_{};
    std::vector<char> commands_{};
    char lastCommand_{'\0'};
    bool cdInitialized_{false};
    bool isPlaying_{false};
    bool isPaused_{false};
    int currentTrack_{0};
};

static void sendMockCdInserted(MockPlayerEngine& engine) {
    PlayerEvent event{PlayerEvent::CD_INSERTED, 0, true, ""};
    event.discId = "mock-disc-id";
    event.trackCount = 10;
    event.trackDurations = {210, 190, 205, 188, 201, 197, 214, 202, 209, 220};
    event.artist = "Mock Artist";
    event.album = "Mock Album";
    event.trackTitles = {
        "Intro", "First Track", "Second Track", "Third Track", "Fourth Track",
        "Fifth Track", "Sixth Track", "Seventh Track", "Eighth Track", "Finale"
    };
    event.mbDiscId = "mock-mb-disc";
    event.releaseId = "mock-release";
    engine.setCdInitialized(true);
    engine.emitEvent(event);

    PlayerEvent metadata{PlayerEvent::CD_METADATA, 0, true, ""};
    metadata.mbDiscId = event.mbDiscId;
    metadata.releaseId = event.releaseId;
    metadata.artist = event.artist;
    metadata.album = event.album;
    metadata.trackTitles = event.trackTitles;
    engine.emitEvent(metadata);
}

static void sendMockPlayback(MockPlayerEngine& engine, int track, int currentTime) {
    PlayerEvent event{PlayerEvent::TRACK_CHANGED, track, false, ""};
    event.trackCount = 10;
    event.trackDurations = {210, 190, 205, 188, 201, 197, 214, 202, 209, 220};
    event.currentTime = currentTime;
    engine.setPlaybackState(true, false, track);
    engine.emitEvent(event);
}

static void sendMockPlayState(MockPlayerEngine& engine, bool playing, int currentTime) {
    PlayerEvent event{PlayerEvent::PLAY_STATE_CHANGED, playing ? 1 : 0, playing, ""};
    event.trackCount = 10;
    event.currentTime = currentTime;
    engine.setPlaybackState(playing, !playing, playing ? 1 : 0);
    engine.emitEvent(event);
}

static void sendMockCdEjected(MockPlayerEngine& engine) {
    PlayerEvent event{PlayerEvent::CD_EJECTED, 0, false, ""};
    engine.setCdInitialized(false);
    engine.emitEvent(event);
}

static const char* findPluginPath() {
    static const char* locations[] = {
        "./build/plugins/player_champagne.so",
        "./plugins/player_champagne.so",
        "./plugins/lcd_interface.so",
        "/usr/local/lib/interface_lcd/plugins/player_champagne/player_champagne.so",
        "/usr/local/lib/interface_lcd/plugins/player_champagne.so",
        "/usr/local/lib/interface_lcd/plugins/lcd_interface.so"
    };

    for (const char* path : locations) {
        if (access(path, F_OK) == 0) {
            return path;
        }
    }

    return locations[0];
}

int main(int argc, char* argv[]) {
    const char* pluginPath = nullptr;
    bool forceMouse = false;
    bool simulate = true;
    int frames = 600;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--plugin") == 0 && i + 1 < argc) {
            pluginPath = argv[++i];
        } else if (strcmp(argv[i], "--mouse") == 0) {
            forceMouse = true;
        } else if (strcmp(argv[i], "--no-sim") == 0) {
            simulate = false;
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::max(1, std::atoi(argv[++i]));
        }
    }

    if (!pluginPath) {
        pluginPath = findPluginPath();
    }

    if (forceMouse) {
        setenv("INTERFACE_LCD_FORCE_MOUSE", "1", 1);
    }

    void* handle = dlopen(pluginPath, RTLD_LAZY);
    if (!handle) {
        std::cerr << "Failed to load plugin: " << dlerror() << std::endl;
        return 1;
    }

    auto createPlugin = reinterpret_cast<CreatePluginFunc>(dlsym(handle, "createPlugin"));
    auto destroyPlugin = reinterpret_cast<DestroyPluginFunc>(dlsym(handle, "destroyPlugin"));

    if (!createPlugin || !destroyPlugin) {
        std::cerr << "Plugin does not export create/destroy" << std::endl;
        dlclose(handle);
        return 1;
    }

    std::unique_ptr<IInterfacePlugin, DestroyPluginFunc> plugin(createPlugin(), destroyPlugin);
    if (!plugin) {
        std::cerr << "Failed to create plugin instance" << std::endl;
        dlclose(handle);
        return 1;
    }

    MockPlayerEngine engine;
    if (!plugin->initialize(&engine)) {
        std::cerr << "Plugin initialize failed (framebuffer/touch required)" << std::endl;
        dlclose(handle);
        return 1;
    }

    auto lastTime = std::chrono::steady_clock::now();

    for (int frame = 0; frame < frames && plugin->isRunning(); ++frame) {
        auto now = std::chrono::steady_clock::now();
        float deltaTime = std::chrono::duration<float>(now - lastTime).count();
        lastTime = now;

        if (simulate) {
            if (frame == 30) {
                std::cout << "[Mock] CD_INSERTED + CD_METADATA" << std::endl;
                sendMockCdInserted(engine);
            } else if (frame == 90) {
                std::cout << "[Mock] PLAY_STATE_CHANGED: playing" << std::endl;
                sendMockPlayState(engine, true, 5);
            } else if (frame == 140) {
                std::cout << "[Mock] TRACK_CHANGED: track 2" << std::endl;
                sendMockPlayback(engine, 2, 12);
            } else if (frame == 220) {
                std::cout << "[Mock] TRACK_CHANGED: track 3" << std::endl;
                sendMockPlayback(engine, 3, 8);
            } else if (frame == 320) {
                std::cout << "[Mock] PLAY_STATE_CHANGED: stopped" << std::endl;
                sendMockPlayState(engine, false, 0);
            } else if (frame == 420) {
                std::cout << "[Mock] CD_EJECTED" << std::endl;
                sendMockCdEjected(engine);
            }
        }

        plugin->update(deltaTime);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    plugin->shutdown();
    dlclose(handle);

    return 0;
}
