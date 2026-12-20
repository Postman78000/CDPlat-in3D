#ifndef PLAYER_ENGINE_H
#define PLAYER_ENGINE_H

#include "cd_play_order.h"
#include "platform.h"
#include "disc_state_replay.h"
#include "media_watch.h"
#include "plugin_interface.h"
#include "spectrum_lcd_adapter.h"
#include <functional>
#include <string>
#include <atomic>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <memory>
#include <thread>
#include <unordered_map>
#include <vector>

// Forward declaration
class IRRemoteHandler;
class BluetoothManager;
class BluetoothSppServer;
class BluetoothHidHostListener;

struct MusicBrainzDiscInfo;

// Forward declarations
class CDDrive;
class AudioOutput;
class AudioPlayer;

class PlayerEngine : public IPlayerEngine {
public:
    PlayerEngine(const char* device = "/dev/cdrom");
    ~PlayerEngine();
    
    // IPlayerEngine implementation
    void executeCommand(char cmd) override;
    void setVolume(int volume) override;
    void setEqualizer(const float* gains, int count, bool enabled) override;
    void setMuted(bool muted) override;
    int volume() const override { return volume_; }
    bool isMuted() const override { return muted_; }
    bool isCDInitialized() const override { return cd_initialized_; }
    bool isPlaying() const override;
    bool isPaused() const override;
    int getCurrentTrack() const override;
    void setEventCallback(std::function<void(const PlayerEvent&)> callback) override;
    
    // Thread control
    bool start();
    void stop();
    bool isRunning() const { return running_; }
    
    // Periodic update (call from main loop to update display during playback)
    void update(float deltaTime);
    
    // Spectrum analyzer interface (for LCD display)
    SpectrumLCDAdapter* getSpectrumAdapter() { return spectrum_adapter_.get(); }
    std::shared_ptr<AudioStream> getSpectrumAsAudioStream() { 
        return std::shared_ptr<AudioStream>(spectrum_adapter_.get(), [](AudioStream*) {}); 
    }
    
    // Replace spectrum adapter (allows plugin to provide custom configuration)
    void setSpectrumAdapter(SpectrumLCDAdapter* adapter);
    
    // Enable verbose logging
    void setVerbose(bool verbose);

    // IR remote learning control
    void startIrLearning() override;
    void cancelIrLearning() override;
    void commitIrLearning() override;
    bool irSensorPresent() const override;

    void enterStandby() override { enqueue(kStandbyEntry); }
    void setPlayModes(bool shuffle, bool repeat) override {
        shuffle_ = shuffle;
        repeat_ = repeat;
    }
    void releaseAudio() override { enqueue(kReleaseAudioEntry); }
    void selectBluetoothDevice(int index) override;
    void configureSpectrum(int bands, bool stereo, int maxLevel) override;
    std::vector<int> getSpectrumLevels() override;
    std::array<double, 2> getOutputLevels() override;
    unsigned capabilities() const override;

private:
    enum class BluetoothScanMode {
        None,
        Input,
        Output
    };

    void run();
    void processCommand(char cmd);
    void processBluetoothSelection(int selectedIndex);
    void enqueue(int entry);
    SpectrumLCDAdapter* activeSpectrumAdapter();
    // Recherche MusicBrainz hors du thread moteur (une seule à la fois)
    void startMetadataLookup(const std::string& mbDiscId);
    void cancelMetadataLookup();
    void unloadDisc();
    void processStandby();
    void reportOpenFailure();
    void sendMetadataEvent(const MusicBrainzDiscInfo& info);
    char mapSppTextCommand(const std::string& command) const;
    std::string handleSppRemoteCommand(const std::string& rawCommand);
    void loadBluetoothCommandsFromResources();
    void migrateLegacyBluetoothCacheToJson();
    void performBluetoothStartupBootstrap();
    char normalizeBluetoothCommand(char cmd) const;
    std::string loadPreferredDeviceEntry(const std::string& key) const;
    void removePreferredDeviceEntry(const std::string& key,
                                    const std::string& secondaryKey = std::string());
    bool configureAudioOutputDevice(const std::string& deviceName, const char* reason);
    bool routeAudioToBluetooth(const std::string& address, const char* reason);
    bool routeAudioToAnalog(const char* reason);
    void loadBluetoothInputPinFromCache();
    std::string getBluetoothInputPinSnapshot();
    void startBluetoothInputListenWindow(int timeoutSeconds);
    void stopBluetoothInputListenWindow();
    void sendEvent(const PlayerEvent& event);
    void notifyRemoteCommand(char cmd);
    void notifyIrLearning(int stage, const std::string& buttonName, int stepIndex, int totalSteps);

    void sendBluetoothDeviceListEvent(const std::vector<BluetoothDeviceInfo>& devices);
    void savePreferredDeviceEntry(const std::string& key, const std::string& value,
                                  const std::string& secondaryKey = std::string(),
                                  const std::string& secondaryValue = std::string());
    
    std::thread thread_;
    std::thread metadata_thread_;
    std::atomic<bool> metadata_cancel_{false};
    std::atomic<bool> running_;
    std::atomic<int> volume_{100};
    std::atomic<bool> muted_{false};
    std::atomic<bool> shuffle_{false};
    std::atomic<bool> repeat_{false};
    // Ordre de lecture : lu et changé par le seul fil des commandes
    cdp::CdPlayOrder order_;
    bool orderShuffled_{false};
    void changeTrack(int step, bool ended);
    void loadVolume();
    void saveVolume() const;
    void applyVolume();
    std::atomic<bool> cd_initialized_;
    
    // Command queue
    // Caractère de commande, ou kSelectionEntry + index d'appareil
    static constexpr int kSelectionEntry = 0x100;
    static constexpr int kStandbyEntry = -1;
    static constexpr int kReleaseAudioEntry = -2;
    static constexpr int kTrackEndEntry = -3;
    std::queue<int> command_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    
    // CD player components
    CDDrive* drive_;
    AudioOutput* output_;
    AudioPlayer* player_;
    std::string analog_audio_device_;
    
    std::string resolved_device_path_;
    const char* device_;
    std::function<void(const PlayerEvent&)> event_callback_;
    std::mutex callback_mutex_;
    
#ifdef HAVE_GPIOD
    // IR remote handler (GPIO)
    std::unique_ptr<IRRemoteHandler> ir_remote_handler_;
#endif

    // Spectrum analyzer (for LCD equalizer display)
    std::unique_ptr<SpectrumLCDAdapter> spectrum_adapter_;
    std::atomic<SpectrumLCDAdapter*> external_spectrum_adapter_;  // Adapter from plugin (overrides internal one)
    // Adaptateurs créés par configureSpectrum, conservés jusqu'à la
    // destruction : le thread audio peut encore en tenir un pointeur
    std::vector<std::unique_ptr<SpectrumLCDAdapter>> configured_spectrum_adapters_;
    std::mutex spectrum_mutex_;
    
    // Bluetooth manager
    std::unique_ptr<BluetoothManager> bluetooth_manager_;
    std::unique_ptr<BluetoothSppServer> bluetooth_spp_server_;
    std::unique_ptr<BluetoothHidHostListener> bluetooth_hid_host_listener_;
    std::atomic<bool> bluetooth_enabled_;
    std::vector<BluetoothDeviceInfo> last_bluetooth_scan_devices_;
    BluetoothScanMode bluetooth_scan_mode_;
    char bt_cmd_toggle_;
    char bt_cmd_scan_input_;
    char bt_cmd_scan_output_;
    char bt_cmd_cancel_selection_;
    char bt_cmd_select_base_;
    int bt_cmd_max_selectable_;
    std::unordered_map<std::string, char> spp_text_command_overrides_;
    std::unordered_map<int, char> hid_keycode_command_overrides_;
    std::atomic<bool> bluetooth_startup_bootstrap_done_;
    std::atomic<bool> bluetooth_startup_bootstrap_started_;
    std::thread bluetooth_startup_thread_;
    std::thread bluetooth_input_listen_thread_;
    std::atomic<bool> bluetooth_input_listen_active_;
    std::atomic<bool> bluetooth_input_listen_cancel_;
    std::mutex bluetooth_input_pin_mutex_;
    std::string bluetooth_input_pin_code_;
    
    // For periodic display updates during playback
    float display_update_timer_;
    static constexpr float DISPLAY_UPDATE_INTERVAL = 0.1f;  // Update every 100ms
    
    // Tray detection
    cdp::MediaWatch media_watch_;
    // Aucune lecture du disque ni du cache avant la première commande 'd'
    bool detection_enabled_{false};
    bool open_failed_{false};               // un échec est affiché à l'écran
    bool last_media_present_{false};        // pour le journal
    cdp::DiscStateReplay disc_state_;       // protégé par callback_mutex_
    
    // Verbose logging
    bool verbose_;
};

#endif // PLAYER_ENGINE_H
