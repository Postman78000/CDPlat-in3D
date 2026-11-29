#include "core/platform_env.h"
#include "core/platform_paths.h"
#include "core/plugin_interface.h"
#include "core/plugin_loader.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class MockPlayerEngine : public IPlayerEngine {
public:
    void executeCommand(char cmd) override {
        lastCommand_ = cmd;
        commands_.push_back(cmd);
        std::cout << "[MockEngine] executeCommand('" << cmd << "')" << std::endl;
        std::lock_guard<std::mutex> lock(receivedMutex_);
        received_.push_back(cmd);
    }

    // Commandes reçues depuis le dernier appel (mode --interactive)
    std::vector<char> takeReceived() {
        std::lock_guard<std::mutex> lock(receivedMutex_);
        std::vector<char> out;
        out.swap(received_);
        return out;
    }

    void selectBluetoothDevice(int index) override {
        std::cout << "[MockEngine] selectBluetoothDevice(" << index << ")" << std::endl;
    }

    void startIrLearning() override {
        std::cout << "[MockEngine] startIrLearning" << std::endl;
        PlayerEvent event{PlayerEvent::IR_LEARNING, 0, false, ""};
        event.irLearningStage = 0;
        event.irButtonName = "Lecture / Pause";
        event.irStepIndex = 1;
        event.irTotalSteps = 9;
        emitEvent(event);
    }
    void cancelIrLearning() override {
        std::cout << "[MockEngine] cancelIrLearning" << std::endl;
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
    // Spectre factice animé, pour vérifier l'égaliseur
    std::vector<int> getSpectrumLevels() override {
        ++phase_;
        std::vector<int> levels(14, 0);
        for (int i = 0; isPlaying_ && i < 14; ++i) {
            levels[static_cast<size_t>(i)] = 1 + (i + phase_ / 4) % 12;
        }
        return levels;
    }
    unsigned capabilities() const override {
        return CAP_BLUETOOTH | CAP_IR | CAP_CD | CAP_AUDIO;
    }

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
    std::mutex receivedMutex_;
    std::vector<char> received_;
    int phase_{0};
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

// Mode --interactive : le moteur factice répond aux commandes comme le vrai
static void react(MockPlayerEngine& engine) {
    for (const char command : engine.takeReceived()) {
        if (command == 'd') {
            sendMockCdInserted(engine);
        } else if (command == 'p') {
            sendMockPlayState(engine, !engine.isPlaying(), 5);
            if (engine.isPlaying()) {
                sendMockPlayback(engine, 1, 5);
            }
        } else if (command == 'e') {
            sendMockCdEjected(engine);
        } else if (command == 'O') {
            PlayerEvent event{PlayerEvent::BLUETOOTH_DEVICE_LIST, 0, true, ""};
            event.bluetoothDevices = {{"Enceinte Salon", "AA:01", true, true},
                                      {"Casque \xC3\xA9t\xC3\xA9", "AA:02", true, false},
                                      {"JBL Flip", "AA:03", false, false}};
            engine.emitEvent(event);
        }
    }
}

int main(int argc, char* argv[]) {
    const char* pluginPath = nullptr;
    bool forceMouse = false;
    bool simulate = true;
    bool interactive = false;
    int frames = 600;
    int slow = 1;   // étire le scénario simulé

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--plugin") == 0 && i + 1 < argc) {
            pluginPath = argv[++i];
        } else if (strcmp(argv[i], "--mouse") == 0) {
            forceMouse = true;
        } else if (strcmp(argv[i], "--interactive") == 0) {
            interactive = true;
            simulate = false;
        } else if (strcmp(argv[i], "--no-sim") == 0) {
            simulate = false;
        } else if (strcmp(argv[i], "--slow") == 0 && i + 1 < argc) {
            slow = std::max(1, std::atoi(argv[++i]));
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = std::max(1, std::atoi(argv[++i]));
        }
    }

    const std::filesystem::path pluginFile = pluginPath
        ? cdp::pathFromUtf8(pluginPath)
        : cdp::findPlugin("player_champagne");

    if (forceMouse) {
        cdp::setEnv("INTERFACE_LCD_FORCE_MOUSE", "1");
    }

    // Déclarée avant le plugin : déchargée après sa destruction
    cdp::PluginLibrary library;
    if (!library.open(pluginFile)) {
        std::cerr << "Failed to load plugin: " << library.error() << std::endl;
        return 1;
    }

    auto createPlugin = reinterpret_cast<CreatePluginFunc>(library.symbol("createPlugin"));
    auto destroyPlugin = reinterpret_cast<DestroyPluginFunc>(library.symbol("destroyPlugin"));

    if (!createPlugin || !destroyPlugin) {
        std::cerr << "Plugin does not export create/destroy" << std::endl;
        return 1;
    }

    std::unique_ptr<IInterfacePlugin, DestroyPluginFunc> plugin(createPlugin(), destroyPlugin);
    if (!plugin) {
        std::cerr << "Failed to create plugin instance" << std::endl;
        return 1;
    }

    MockPlayerEngine engine;
    if (!plugin->initialize(&engine)) {
        std::cerr << "Plugin initialize failed" << std::endl;
        return 1;
    }

    auto runFrames = [&]() {
        auto lastTime = std::chrono::steady_clock::now();

        for (int frame = 0; frame < frames && plugin->isRunning(); ++frame) {
            auto now = std::chrono::steady_clock::now();
            float deltaTime = std::chrono::duration<float>(now - lastTime).count();
            lastTime = now;

            if (simulate) {
                if (frame == 30 * slow) {
                    std::cout << "[Mock] CD_INSERTED + CD_METADATA" << std::endl;
                    sendMockCdInserted(engine);
                } else if (frame == 90 * slow) {
                    std::cout << "[Mock] PLAY_STATE_CHANGED: playing" << std::endl;
                    sendMockPlayState(engine, true, 5);
                } else if (frame == 140 * slow) {
                    std::cout << "[Mock] TRACK_CHANGED: track 2" << std::endl;
                    sendMockPlayback(engine, 2, 12);
                } else if (frame == 220 * slow) {
                    std::cout << "[Mock] TRACK_CHANGED: track 3" << std::endl;
                    sendMockPlayback(engine, 3, 8);
                } else if (frame == 320 * slow) {
                    std::cout << "[Mock] PLAY_STATE_CHANGED: stopped" << std::endl;
                    sendMockPlayState(engine, false, 0);
                } else if (frame == 420 * slow) {
                    std::cout << "[Mock] CD_EJECTED" << std::endl;
                    sendMockCdEjected(engine);
                }
            }

            if (interactive) {
                react(engine);
            }
            plugin->update(deltaTime);
            std::this_thread::sleep_for(std::chrono::milliseconds(16));
        }
    };

    if (plugin->wantsMainThread()) {
        std::thread updates([&]() {
            runFrames();
            plugin->requestStop();
        });
        plugin->runMainThread();
        updates.join();
    } else {
        runFrames();
    }

    plugin->shutdown();

    return 0;
}
