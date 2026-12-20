#include "player_engine.h"
#include "equalizer.h"
#include "platform_paths.h"
#include "../src/CDDrive.hpp"
#include "../src/AudioOutput.hpp"
#include "../src/AudioPlayer.hpp"
#include "../src/MusicBrainzClient.hpp"
#include "pcm_output.h"
#include "../src/BluetoothManager.hpp"
#include "../src/BluetoothSppServer.hpp"
#include "../src/BluetoothHidHostListener.hpp"
#include <cstdio>
#include <chrono>
#include <thread>
#include <fstream>
#include <filesystem>
#include <system_error>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <cstdarg>
#include <nlohmann/json.hpp>
#include "../src/ir_remote_handler.hpp"
#include "../src/runtime_log.h"

namespace {
using json = nlohmann::json;

constexpr char kCmdBluetoothToggle = 'T';
constexpr char kCmdBluetoothScanInput = 'I';
constexpr char kCmdBluetoothScanOutput = 'O';
constexpr char kCmdBluetoothCancelSelection = 'X';

constexpr char kLegacyCmdBluetoothToggle = 't';
constexpr char kLegacyCmdBluetoothScanInput = 'i';
constexpr char kLegacyCmdBluetoothScanOutput = 'o';

constexpr char kCmdBluetoothSelectBase = 'A';
constexpr int kCmdBluetoothMaxSelectable = 26;
constexpr char kCmdBluetoothInputPinSubmit = 'P';

constexpr const char* kPreferredDevicesFile = "preferred_devices.json";
constexpr const char* kVolumeFile = "cd_volume.json";
constexpr int kRemoteVolumeStep = 5;
constexpr const char* kBluetoothInputPinFile = "input_pairing_pin.txt";

char parseCommandChar(const json& node, const char* key, char fallback) {
    if (!node.contains(key) || !node[key].is_string()) {
        return fallback;
    }
    const std::string value = node[key].get<std::string>();
    if (value.empty()) {
        return fallback;
    }
    return value[0];
}

void verboseLog(bool enabled, const char* fmt, ...) {
    if (!enabled || !fmt) {
        return;
    }

    va_list args;
    va_start(args, fmt);
    std::vfprintf(stderr, fmt, args);
    va_end(args);
}

std::string normalizeSppCommandKey(const std::string& command) {
    if (command.empty()) {
        return std::string();
    }

    std::string normalized = command;
    normalized.erase(normalized.begin(), std::find_if(normalized.begin(), normalized.end(), [](unsigned char c) {
        return !std::isspace(c);
    }));
    normalized.erase(std::find_if(normalized.rbegin(), normalized.rend(), [](unsigned char c) {
        return !std::isspace(c);
    }).base(), normalized.end());

    if (normalized.empty()) {
        return std::string();
    }

    std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char c) {
        if (c == '-' || c == ' ') {
            return '_';
        }
        return static_cast<char>(std::toupper(c));
    });

    return normalized;
}
}

PlayerEngine::PlayerEngine(const char* device)
    : running_(false)
    , cd_initialized_(false)
    , drive_(nullptr)
    , output_(nullptr)
    , player_(nullptr)
    , analog_audio_device_((std::getenv("CDPLAT_IN3D_ALSA_DEVICE") && std::getenv("CDPLAT_IN3D_ALSA_DEVICE")[0] != '\0')
                               ? std::getenv("CDPLAT_IN3D_ALSA_DEVICE")
                               : "default")
    , resolved_device_path_(CDDrive::resolveDevicePath(device))
    , device_(resolved_device_path_.c_str())
    , spectrum_adapter_(std::make_unique<SpectrumLCDAdapter>(14, true, 5))
    , external_spectrum_adapter_(nullptr)
    , bluetooth_manager_(std::make_unique<BluetoothManager>())
    , bluetooth_spp_server_(std::make_unique<BluetoothSppServer>())
    , bluetooth_hid_host_listener_(std::make_unique<BluetoothHidHostListener>())
    , bluetooth_enabled_(false)
    , bluetooth_scan_mode_(BluetoothScanMode::None)
    , bt_cmd_toggle_(kCmdBluetoothToggle)
    , bt_cmd_scan_input_(kCmdBluetoothScanInput)
    , bt_cmd_scan_output_(kCmdBluetoothScanOutput)
    , bt_cmd_cancel_selection_(kCmdBluetoothCancelSelection)
    , bt_cmd_select_base_(kCmdBluetoothSelectBase)
    , bt_cmd_max_selectable_(kCmdBluetoothMaxSelectable)
    , bluetooth_startup_bootstrap_done_(false)
    , bluetooth_startup_bootstrap_started_(false)
    , bluetooth_input_listen_active_(false)
    , bluetooth_input_listen_cancel_(false)
    , display_update_timer_(0.0f)
    , verbose_(false)
{
    migrateLegacyBluetoothCacheToJson();
    loadBluetoothCommandsFromResources();
    loadBluetoothInputPinFromCache();
}

PlayerEngine::~PlayerEngine() {
    stop();
}

bool PlayerEngine::start() {
    if (running_) {
        return true;
    }
    
    running_ = true;

    try {
        thread_ = std::thread(&PlayerEngine::run, this);
    } catch (const std::system_error& e) {
        runtime_log::errorf("Failed to create player engine thread: %s", e.what());
        running_ = false;
        return false;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    return true;
}

void PlayerEngine::stop() {
    if (!running_) {
        return;
    }
    
    running_ = false;

    if (bluetooth_spp_server_) {
        bluetooth_spp_server_->stop();
    }

    if (bluetooth_hid_host_listener_) {
        bluetooth_hid_host_listener_->stop();
    }
    
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        queue_cv_.notify_one();
    }
    
    if (thread_.joinable()) {
        thread_.join();
    }

    cancelMetadataLookup();

    if (bluetooth_startup_thread_.joinable()) {
        bluetooth_startup_thread_.join();
    }

    stopBluetoothInputListenWindow();

#ifdef HAVE_GPIOD
    if (ir_remote_handler_) {
        ir_remote_handler_->stop();
        ir_remote_handler_.reset();
    }
#endif

    if (player_) {
        delete player_;
        player_ = nullptr;
    }
    if (output_) {
        delete output_;
        output_ = nullptr;
    }
    if (drive_) {
        delete drive_;
        drive_ = nullptr;
    }
    
    cd_initialized_ = false;
}

char PlayerEngine::mapSppTextCommand(const std::string& command) const {
    const std::string normalized = normalizeSppCommandKey(command);

    if (normalized.empty()) {
        return '\0';
    }

    if (normalized.size() == 1) {
        return static_cast<char>(std::tolower(normalized[0]));
    }

    const auto it = spp_text_command_overrides_.find(normalized);
    if (it != spp_text_command_overrides_.end()) {
        return it->second;
    }

    if (normalized == "PLAY" || normalized == "PAUSE" || normalized == "PLAY_PAUSE" || normalized == "PLAYPAUSE") {
        return 'p';
    }
    if (normalized == "KEY_PLAYPAUSE") {
        return 'p';
    }
    if (normalized == "STOP") {
        return 's';
    }
    if (normalized == "KEY_STOPCD") {
        return 's';
    }
    if (normalized == "NEXT" || normalized == "NEXT_TRACK") {
        return 'n';
    }
    if (normalized == "KEY_NEXTSONG") {
        return 'n';
    }
    if (normalized == "PREVIOUS" || normalized == "PREVIOUS_TRACK") {
        return 'b';
    }
    if (normalized == "KEY_PREVIOUSSONG") {
        return 'b';
    }
    if (normalized == "EJECT") {
        return 'e';
    }
    if (normalized == "KEY_EJECTCD") {
        return 'e';
    }
    if (normalized == "POWER_ON") {
        return 'd';
    }
    if (normalized == "POWER_OFF") {
        return 's';
    }
    if (normalized == "KEY_POWER") {
        return 'd';
    }
    if (normalized == "VOLUME_UP") {
        return '+';
    }
    if (normalized == "KEY_VOLUMEUP") {
        return '+';
    }
    if (normalized == "VOLUME_DOWN") {
        return '-';
    }
    if (normalized == "KEY_VOLUMEDOWN") {
        return '-';
    }
    if (normalized == "MUTE") {
        return 'm';
    }
    if (normalized == "KEY_MUTE") {
        return 'm';
    }

    return '\0';
}

std::string PlayerEngine::handleSppRemoteCommand(const std::string& rawCommand) {
    auto trim = [](const std::string& value) {
        const auto begin = value.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) {
            return std::string();
        }
        const auto end = value.find_last_not_of(" \t\r\n");
        return value.substr(begin, end - begin + 1);
    };

    auto toUpper = [](std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });
        return value;
    };

    const std::string trimmed = trim(rawCommand);
    if (trimmed.empty()) {
        return "ERR EMPTY_COMMAND";
    }

    const std::string upperTrimmed = toUpper(trimmed);
    if (upperTrimmed.rfind("HELLO", 0) == 0) {
        return "HELLO_ACK CDPLAYER 1";
    }

    if (upperTrimmed == "PING" || upperTrimmed == "HEARTBEAT") {
        return "PONG";
    }

    std::string action = trimmed;
    if (upperTrimmed.rfind("CMD ", 0) == 0) {
        action = trim(trimmed.substr(4));
        if (action.empty()) {
            return "ERR EMPTY_ACTION";
        }
    }

    const char mapped = mapSppTextCommand(action);
    if (mapped == '\0') {
        verboseLog(verbose_, "[PlayerEngine][SPP] Ignored unknown command: %s\n", action.c_str());
        return "ERR UNKNOWN_COMMAND";
    }

    verboseLog(verbose_, "[PlayerEngine][SPP] %s -> '%c'\n", action.c_str(), mapped);
    notifyRemoteCommand(mapped);
    executeCommand(mapped);
    return "ACK " + toUpper(action);
}

void PlayerEngine::setVerbose(bool verbose) {
    verbose_ = verbose;
}

void PlayerEngine::notifyRemoteCommand(char cmd) {
    if (cmd == '\0') {
        return;
    }

    PlayerEvent event{PlayerEvent::REMOTE_COMMAND, 0, false, ""};
    event.commandChar = cmd;
    sendEvent(event);
}

void PlayerEngine::notifyIrLearning(int stage, const std::string& buttonName, int stepIndex, int totalSteps) {
    PlayerEvent ev{PlayerEvent::IR_LEARNING, 0, false, ""};
    ev.irLearningStage = stage;
    ev.irButtonName = buttonName;
    ev.irStepIndex = stepIndex;
    ev.irTotalSteps = totalSteps;
    sendEvent(ev);
}

void PlayerEngine::startIrLearning() {
#ifdef HAVE_GPIOD
    if (!ir_remote_handler_) {
        notifyIrLearning(static_cast<int>(IRLearningStage::FAILED), "IR indisponible", 0, 0);
        return;
    }
    const auto seq = IRRemoteHandler::defaultLearningSequence();
    ir_remote_handler_->startLearning(seq, [this](const IRLearningEvent& ev) {
        notifyIrLearning(static_cast<int>(ev.stage), ev.button_name, ev.step_index, ev.total_steps);
    });
#else
    notifyIrLearning(static_cast<int>(IRLearningStage::FAILED), "IR indisponible", 0, 0);
#endif
}

bool PlayerEngine::irSensorPresent() const {
#ifdef HAVE_GPIOD
    return ir_remote_handler_ && ir_remote_handler_->sensorPresent();
#else
    return false;
#endif
}

void PlayerEngine::cancelIrLearning() {
#ifdef HAVE_GPIOD
    if (ir_remote_handler_) ir_remote_handler_->cancelLearning();
#endif
}

void PlayerEngine::commitIrLearning() {
#ifdef HAVE_GPIOD
    if (ir_remote_handler_) ir_remote_handler_->commitLearnedRemote();
#endif
}

void PlayerEngine::setSpectrumAdapter(SpectrumLCDAdapter* adapter) {
    external_spectrum_adapter_ = adapter;
    if (player_) {
        player_->setSpectrumAdapter(adapter);
    }
}

SpectrumLCDAdapter* PlayerEngine::activeSpectrumAdapter() {
    SpectrumLCDAdapter* external = external_spectrum_adapter_.load();
    return external ? external : spectrum_adapter_.get();
}

void PlayerEngine::configureSpectrum(int bands, bool stereo, int maxLevel) {
    if (bands <= 0 || maxLevel <= 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(spectrum_mutex_);
    auto adapter = std::make_unique<SpectrumLCDAdapter>(static_cast<size_t>(bands), stereo, 5, maxLevel);
    if (isPlaying()) {
        adapter->start();
    }
    setSpectrumAdapter(adapter.get());
    configured_spectrum_adapters_.push_back(std::move(adapter));
}

std::array<double, 2> PlayerEngine::getOutputLevels() {
    std::lock_guard<std::mutex> lock(spectrum_mutex_);
    SpectrumLCDAdapter* adapter = activeSpectrumAdapter();     // celui qui reçoit le son
    return adapter ? adapter->levelsDb() : std::array<double, 2>{-120.0, -120.0};
}

std::vector<int> PlayerEngine::getSpectrumLevels() {
    std::lock_guard<std::mutex> lock(spectrum_mutex_);
    SpectrumLCDAdapter* adapter = activeSpectrumAdapter();
    return adapter ? adapter->getLevels() : std::vector<int>();
}

unsigned PlayerEngine::capabilities() const {
    unsigned caps = CAP_CD | CAP_AUDIO;
#if CDP_HAS_BLUEZ
    caps |= CAP_BLUETOOTH;
#endif
#if CDP_HAS_GPIOD
    caps |= CAP_IR;
#endif
    return caps;
}

// Plage voisine selon les modes ; `ended` : la plage en cours est finie
void PlayerEngine::changeTrack(int step, bool ended) {
    if (!cd_initialized_ || !drive_) {
        return;
    }
    const bool shuffle = shuffle_;
    if (shuffle != orderShuffled_) {
        orderShuffled_ = shuffle;
        order_.reset();
    }
    const int count = drive_->getTrackCount();
    const int track = order_.next(player_->getCurrentTrack(), count, step, shuffle, repeat_, ended);
    if (track == 0) {
        processCommand('s');        // fin du disque
        return;
    }
    if (player_->goToTrack(track)) {
        PlayerEvent event{PlayerEvent::TRACK_CHANGED, player_->getCurrentTrack(), false, ""};
        event.discId.clear();
        event.trackCount = count;
        event.trackDurations.clear();
        sendEvent(event);
    }
}

void PlayerEngine::executeCommand(char cmd) {
    enqueue(static_cast<unsigned char>(cmd));
}

void PlayerEngine::selectBluetoothDevice(int index) {
    if (index >= 0 && index < kCmdBluetoothMaxSelectable) {
        enqueue(kSelectionEntry + index);
    }
}

void PlayerEngine::enqueue(int entry) {
    if (!running_) {
        return;
    }

    std::lock_guard<std::mutex> lock(queue_mutex_);
    command_queue_.push(entry);
    queue_cv_.notify_one();
}

void PlayerEngine::setEventCallback(std::function<void(const PlayerEvent&)> callback) {
    std::lock_guard<std::mutex> lock(callback_mutex_);
    event_callback_ = callback;
    // Le disque a pu être ouvert avant que cette interface n'écoute
    disc_state_.replay(event_callback_);
}

bool PlayerEngine::isPlaying() const {
    return player_ && player_->isPlaying();
}

bool PlayerEngine::isPaused() const {
    return player_ && player_->isPaused();
}

int PlayerEngine::getCurrentTrack() const {
    return player_ ? player_->getCurrentTrack() : 0;
}

void PlayerEngine::sendEvent(const PlayerEvent& event) {
    // Map event types to names for debugging
    const char* eventName = "UNKNOWN";
    switch (event.type) {
        case PlayerEvent::CD_INSERTED: eventName = "CD_INSERTED"; break;
        case PlayerEvent::CD_EJECTED: eventName = "CD_EJECTED"; break;
        case PlayerEvent::PLAY_STATE_CHANGED: eventName = "PLAY_STATE_CHANGED"; break;
        case PlayerEvent::TRACK_CHANGED: eventName = "TRACK_CHANGED"; break;
        case PlayerEvent::CD_METADATA: eventName = "CD_METADATA"; break;
        case PlayerEvent::PLAYER_ERROR: eventName = "PLAYER_ERROR"; break;
        case PlayerEvent::BLUETOOTH_DEVICE_LIST: eventName = "BLUETOOTH_DEVICE_LIST"; break;
        case PlayerEvent::BLUETOOTH_CONNECTED: eventName = "BLUETOOTH_CONNECTED"; break;
        case PlayerEvent::BLUETOOTH_DISCONNECTED: eventName = "BLUETOOTH_DISCONNECTED"; break;
        case PlayerEvent::REMOTE_COMMAND: eventName = "REMOTE_COMMAND"; break;
        case PlayerEvent::IR_LEARNING: eventName = "IR_LEARNING"; break;
        case PlayerEvent::CD_LOOKUP_STATUS: eventName = "CD_LOOKUP_STATUS"; break;
        case PlayerEvent::VOLUME_CHANGED: eventName = "VOLUME_CHANGED"; break;
    }
    
    const bool isBluetoothEvent =
        event.type == PlayerEvent::BLUETOOTH_DEVICE_LIST ||
        event.type == PlayerEvent::BLUETOOTH_CONNECTED ||
        event.type == PlayerEvent::BLUETOOTH_DISCONNECTED;

    if (isBluetoothEvent) {
        verboseLog(verbose_, "[PlayerEngine] -> Event: %s | Track: %d | Value: %d | Bool: %s\n",
               eventName, event.intValue, event.trackCount, event.boolValue ? "true" : "false");
    }
    
    std::lock_guard<std::mutex> lock(callback_mutex_);
    disc_state_.record(event);
    if (event_callback_) {
        event_callback_(event);
    }
}

void PlayerEngine::sendBluetoothDeviceListEvent(const std::vector<BluetoothDeviceInfo>& devices) {
    PlayerEvent event{PlayerEvent::BLUETOOTH_DEVICE_LIST, 0, true, ""};
    event.bluetoothDevices = devices;
    sendEvent(event);
}

void PlayerEngine::savePreferredDeviceEntry(const std::string& key, const std::string& value,
                                            const std::string& secondaryKey,
                                            const std::string& secondaryValue) {
    if (key.empty() || value.empty()) {
        return;
    }

    const auto filePath = cdp::cacheFile(kPreferredDevicesFile);
    json data = json::object();

    {
        std::ifstream in(filePath);
        if (in.is_open()) {
            try {
                in >> data;
                if (!data.is_object()) {
                    data = json::object();
                }
            } catch (const json::exception&) {
                data = json::object();
            }
        }
    }

    data[key] = value;
    if (!secondaryKey.empty()) {
        data[secondaryKey] = secondaryValue;
    }

    std::ofstream out(filePath, std::ios::trunc);
    if (out.is_open()) {
        out << data.dump(2);
    }
}

void PlayerEngine::migrateLegacyBluetoothCacheToJson() {
    const auto legacyPath = cdp::cacheFile("bluetooth_device.txt");
    std::ifstream legacy(legacyPath);
    if (!legacy.is_open()) {
        return;
    }

    std::string legacyValue;
    std::getline(legacy, legacyValue);
    legacy.close();  // requis sous Windows avant suppression
    std::error_code removeError;

    while (!legacyValue.empty()) {
        const char tail = legacyValue.back();
        if (tail == '\n' || tail == '\r' || tail == ' ' || tail == '\t') {
            legacyValue.pop_back();
            continue;
        }
        break;
    }

    if (legacyValue.empty()) {
        std::filesystem::remove(legacyPath, removeError);
        return;
    }

    if (loadPreferredDeviceEntry("output").empty()) {
        savePreferredDeviceEntry("output", legacyValue);
        verboseLog(verbose_,
               "[PlayerEngine] Migrated legacy Bluetooth cache to preferred_devices.json (output=%s)\n",
               legacyValue.c_str());
    }

    std::filesystem::remove(legacyPath, removeError);
}

void PlayerEngine::loadVolume() {
    std::ifstream in(cdp::cacheFile(kVolumeFile));
    if (!in.is_open()) {
        return;
    }
    try {
        json data;
        in >> data;
        if (data.is_object()) {
            if (data.contains("volume") && data["volume"].is_number_integer()) {
                volume_ = std::clamp(data["volume"].get<int>(), 0, 100);
            }
            if (data.contains("muted") && data["muted"].is_boolean()) {
                muted_ = data["muted"].get<bool>();
            }
        }
    } catch (const json::exception&) {
    }
}

void PlayerEngine::saveVolume() const {
    std::ofstream out(cdp::cacheFile(kVolumeFile), std::ios::trunc);
    if (out.is_open()) {
        out << json{{"volume", volume_.load()}, {"muted", muted_.load()}}.dump();
    }
}

void PlayerEngine::applyVolume() {
    if (player_) {
        player_->setVolume(volume_);
        player_->setMuted(muted_);
    }
}

void PlayerEngine::setEqualizer(const float* gains, int count, bool enabled) {
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(cdp::EqDevice::Cd);
    for (int band = 0; band < count && band < cdp::kEqBands; ++band) {
        settings.setGain(band, gains[band]);
    }
    settings.setEnabled(enabled);
}

void PlayerEngine::setVolume(int volume) {
    volume_ = std::clamp(volume, 0, 100);
    applyVolume();
    saveVolume();
}

void PlayerEngine::setMuted(bool muted) {
    muted_ = muted;
    applyVolume();
    saveVolume();
}

std::string PlayerEngine::loadPreferredDeviceEntry(const std::string& key) const {
    if (key.empty()) {
        return std::string();
    }

    const auto filePath = cdp::cacheFile(kPreferredDevicesFile);
    std::ifstream in(filePath);
    if (!in.is_open()) {
        return std::string();
    }

    try {
        json data;
        in >> data;
        if (!data.is_object() || !data.contains(key) || !data[key].is_string()) {
            return std::string();
        }
        std::string value = data[key].get<std::string>();
        if (value.empty()) {
            return std::string();
        }
        return value;
    } catch (const json::exception&) {
        return std::string();
    }
}

bool PlayerEngine::configureAudioOutputDevice(const std::string& deviceName, const char* reason) {
    if (!output_ || deviceName.empty()) {
        return false;
    }

    if (output_->getDevice() == deviceName && output_->isInitialized()) {
        return true;
    }

    const bool playing = player_ && player_->isPlaying();
    const bool paused = player_ && player_->isPaused();
    if (playing || paused) {
        player_->stop();
    }

    const bool ok = output_->setDevice(deviceName);
    if (ok) {
        // Les autres appareils suivent la sortie choisie ici (EF-FMT-11)
        cdp::setAudioDeviceName(deviceName);
    }
    verboseLog(verbose_,
               "[PlayerEngine][BT][AUDIO] route reason=%s device=%s => %s\n",
               reason ? reason : "unknown",
               deviceName.c_str(),
               ok ? "OK" : "FAIL");
    return ok;
}

bool PlayerEngine::routeAudioToBluetooth(const std::string& address, const char* reason) {
#if CDP_HAS_BLUEZ && CDP_AUDIO_ALSA
    if (address.empty()) {
        return false;
    }
    if (configureAudioOutputDevice("bluealsa:DEV=" + address + ",PROFILE=a2dp", reason)) {
        return true;
    }
    // Pas de BlueALSA (Raspberry Pi OS récent) : le serveur de son (PipeWire ou PulseAudio) porte la
    // sortie Bluetooth, sous un nom tiré de l'adresse. Elle apparaît peu après la connexion
    std::string id = address;
    std::replace(id.begin(), id.end(), ':', '_');
    for (int attempt = 0; attempt < 4; ++attempt) {
        if (attempt > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
        if (configureAudioOutputDevice("pulse:bluez_output." + id + ".1", reason) ||
            configureAudioOutputDevice("pulse:bluez_sink." + id + ".a2dp_sink", reason)) {
            return true;
        }
    }
    // Aucune sortie Bluetooth : la sortie du système reste utilisable
    routeAudioToAnalog("bluetooth-output-unavailable");
    return false;
#else
    (void)address;
    (void)reason;
    return false;
#endif
}

bool PlayerEngine::routeAudioToAnalog(const char* reason) {
    return configureAudioOutputDevice(analog_audio_device_, reason);
}

void PlayerEngine::removePreferredDeviceEntry(const std::string& key,
                                              const std::string& secondaryKey) {
    if (key.empty()) {
        return;
    }

    const auto filePath = cdp::cacheFile(kPreferredDevicesFile);
    std::ifstream in(filePath);
    if (!in.is_open()) {
        return;
    }

    json data = json::object();
    try {
        in >> data;
        if (!data.is_object()) {
            return;
        }
    } catch (const json::exception&) {
        return;
    }

    data.erase(key);
    if (!secondaryKey.empty()) {
        data.erase(secondaryKey);
    }

    std::ofstream out(filePath, std::ios::trunc);
    if (out.is_open()) {
        out << data.dump(2);
    }
}

void PlayerEngine::loadBluetoothCommandsFromResources() {
    // Interface web (build ou installation), puis arbre des sources
    std::vector<std::filesystem::path> candidates;
    if (const char* webRoot = std::getenv("CDPLAT_IN3D_WEBROOT")) {
        candidates.push_back(cdp::pathFromUtf8(webRoot) / "assets" / "ressources.json");
    }
    for (const auto& webRoot : cdp::webRootCandidates()) {
        candidates.push_back(webRoot / "assets" / "ressources.json");
    }
    candidates.push_back("ui/appareils/cd/standard.json");
    candidates.push_back("../ui/appareils/cd/standard.json");

    for (const auto& path : candidates) {
        std::ifstream in(path);
        if (!in.is_open()) {
            continue;
        }

        try {
            json data;
            in >> data;
            spp_text_command_overrides_.clear();
            hid_keycode_command_overrides_.clear();

            auto registerSppAlias = [this](const std::string& alias, char mapped) {
                if (mapped == '\0') {
                    return;
                }
                const std::string normalizedAlias = normalizeSppCommandKey(alias);
                if (normalizedAlias.empty()) {
                    return;
                }
                spp_text_command_overrides_[normalizedAlias] = mapped;
            };

            auto parseKeyEvent = [](const json& node, const char* key) {
                if (!node.contains(key) || !node[key].is_string()) {
                    return '\0';
                }
                const std::string value = node[key].get<std::string>();
                if (value.empty()) {
                    return '\0';
                }
                return value[0];
            };

            if (data.contains("remote_control") && data["remote_control"].is_object()) {
                const auto& remote = data["remote_control"];
                if (remote.contains("key_mappings") && remote["key_mappings"].is_object()) {
                    for (const auto& item : remote["key_mappings"].items()) {
                        const auto& node = item.value();
                        if (!node.is_object()) {
                            continue;
                        }

                        const char mapped = parseKeyEvent(node, "key_event");
                        if (mapped == '\0') {
                            continue;
                        }

                        registerSppAlias(node.value("spp_command", std::string()), mapped);
                        registerSppAlias(node.value("avrcp_command", std::string()), mapped);
                        registerSppAlias(node.value("action", std::string()), mapped);
                        registerSppAlias(node.value("name", std::string()), mapped);

                        try {
                            const int keyCode = std::stoi(item.key());
                            hid_keycode_command_overrides_[keyCode] = mapped;
                        } catch (...) {
                        }
                    }
                }
            }

            if (data.contains("buttons") && data["buttons"].is_array()) {
                for (const auto& btn : data["buttons"]) {
                    const char buttonCmd = parseKeyEvent(btn, "key_event");
                    if (buttonCmd != '\0') {
                        registerSppAlias(btn.value("bluetooth_command", std::string()), buttonCmd);
                    }

                    if (btn.value("name", "") != "bluetooth") {
                        continue;
                    }
                    bt_cmd_toggle_ = parseCommandChar(btn, "key_event", bt_cmd_toggle_);
                    bt_cmd_scan_input_ = parseCommandChar(btn, "long_press_command", bt_cmd_scan_input_);
                    break;
                }
            }

            if (data.contains("popups") && data["popups"].is_array()) {
                for (const auto& popup : data["popups"]) {
                    if (popup.value("name", "") != "bluetooth_popup") {
                        continue;
                    }
                    bt_cmd_scan_output_ = parseCommandChar(popup, "scan_output_command", bt_cmd_scan_output_);
                    bt_cmd_cancel_selection_ = parseCommandChar(popup, "cancel_command", bt_cmd_cancel_selection_);
                    bt_cmd_select_base_ = parseCommandChar(popup, "select_base_command", bt_cmd_select_base_);
                    bt_cmd_max_selectable_ = popup.value("select_max", bt_cmd_max_selectable_);
                    if (bt_cmd_max_selectable_ <= 0 || bt_cmd_max_selectable_ > kCmdBluetoothMaxSelectable) {
                        bt_cmd_max_selectable_ = kCmdBluetoothMaxSelectable;
                    }
                    break;
                }
            }

            verboseLog(verbose_,
                       "[PlayerEngine] Bluetooth cmd map loaded (%s): toggle=%c input=%c output=%c cancel=%c selectBase=%c max=%d sppAliases=%zu hidKeys=%zu\n",
                       cdp::pathToUtf8(path).c_str(),
                       bt_cmd_toggle_,
                       bt_cmd_scan_input_,
                       bt_cmd_scan_output_,
                       bt_cmd_cancel_selection_,
                       bt_cmd_select_base_,
                       bt_cmd_max_selectable_,
                       spp_text_command_overrides_.size(),
                       hid_keycode_command_overrides_.size());
            return;
        } catch (const json::exception&) {
            continue;
        }
    }
}

char PlayerEngine::normalizeBluetoothCommand(char cmd) const {
    if (cmd == bt_cmd_toggle_) {
        return kCmdBluetoothToggle;
    }
    if (cmd == bt_cmd_scan_input_) {
        return kCmdBluetoothScanInput;
    }
    if (cmd == bt_cmd_scan_output_) {
        return kCmdBluetoothScanOutput;
    }
    if (cmd == bt_cmd_cancel_selection_) {
        return kCmdBluetoothCancelSelection;
    }

    if (cmd >= bt_cmd_select_base_ &&
        cmd < static_cast<char>(bt_cmd_select_base_ + bt_cmd_max_selectable_)) {
        const int offset = cmd - bt_cmd_select_base_;
        if (offset >= 0 && offset < kCmdBluetoothMaxSelectable) {
            return static_cast<char>(kCmdBluetoothSelectBase + offset);
        }
    }

    return cmd;
}

void PlayerEngine::update(float deltaTime) {
    // Send periodic TRACK_CHANGED events to update display during playback
    if (player_ && player_->isPlaying()) {
        display_update_timer_ += deltaTime;
        if (display_update_timer_ >= DISPLAY_UPDATE_INTERVAL) {
            display_update_timer_ = 0.0f;
            
            int currentTrack = player_->getCurrentTrack();
            int currentTime = player_->getCurrentTime();
            
            PlayerEvent event{PlayerEvent::TRACK_CHANGED, currentTrack, false, ""};
            event.trackCount = drive_ ? drive_->getTrackCount() : 0;
            event.trackDurations = drive_ ? drive_->getTrackDurations() : std::vector<int>();
            event.currentTime = currentTime;
            sendEvent(event);
        }
    }
}
void PlayerEngine::performBluetoothStartupBootstrap() {
    if (!bluetooth_manager_) {
        bluetooth_startup_bootstrap_done_.store(true);
        return;
    }

    bluetooth_manager_->enableBluetooth();

    const std::string preferredOutput = loadPreferredDeviceEntry("output");
    verboseLog(verbose_,
               "[PlayerEngine][BT-Startup] Preferred output from cache: %s\n",
               preferredOutput.empty() ? "<none>" : preferredOutput.c_str());
    bool outputConnected = false;

    if (!preferredOutput.empty()) {
        const bool pairOutOk = bluetooth_manager_->pairOutputDevice(preferredOutput);
        verboseLog(verbose_,
                   "[PlayerEngine][BT-Startup] Pair preferred output %s => %s\n",
                   preferredOutput.c_str(),
                   pairOutOk ? "OK" : "FAIL");
        outputConnected = pairOutOk && bluetooth_manager_->connectOutputDevice(preferredOutput);
        verboseLog(verbose_,
                   "[PlayerEngine][BT-Startup] Connect preferred output %s => %s\n",
                   preferredOutput.c_str(),
                   outputConnected ? "OK" : "FAIL");
        if (outputConnected) {
            routeAudioToBluetooth(preferredOutput, "startup-preferred-output");
            PlayerEvent event{PlayerEvent::BLUETOOTH_CONNECTED, 0, true, ""};
            event.stringValue = preferredOutput;
            sendEvent(event);
        }
    }

    if (!outputConnected) {
        runtime_log::warningf("[PlayerEngine][BT-Startup] Preferred output not connected, waiting for user selection.");
    }

    const std::string preferredInput = loadPreferredDeviceEntry("input");
    verboseLog(verbose_,
               "[PlayerEngine][BT-Startup] Preferred input from cache: %s\n",
               preferredInput.empty() ? "<none>" : preferredInput.c_str());
        bluetooth_scan_mode_ = BluetoothScanMode::Input;
        last_bluetooth_scan_devices_.clear();
        verboseLog(verbose_,
                   "[PlayerEngine][BT-Startup] Passive input listening mode enabled (no startup pair/connect, no popup list).\n");

    bluetooth_startup_bootstrap_done_.store(true);
}

void PlayerEngine::loadBluetoothInputPinFromCache() {
    const auto filePath = cdp::cacheFile(kBluetoothInputPinFile);
    std::ifstream file(filePath);
    if (!file.is_open()) {
        return;
    }

    std::string pin;
    std::getline(file, pin);

    pin.erase(std::remove_if(pin.begin(), pin.end(), [](unsigned char c) {
        return !std::isdigit(c);
    }), pin.end());

    if (pin.size() > 6) {
        pin.resize(6);
    }

    std::lock_guard<std::mutex> lock(bluetooth_input_pin_mutex_);
    bluetooth_input_pin_code_ = pin;
}

std::string PlayerEngine::getBluetoothInputPinSnapshot() {
    std::lock_guard<std::mutex> lock(bluetooth_input_pin_mutex_);
    return bluetooth_input_pin_code_;
}

void PlayerEngine::stopBluetoothInputListenWindow() {
    bluetooth_input_listen_cancel_.store(true);
    if (bluetooth_input_listen_thread_.joinable()) {
        bluetooth_input_listen_thread_.join();
    }
    if (bluetooth_manager_) {
        bluetooth_manager_->setPassiveInputPairingMode(false);
    }
    bluetooth_input_listen_active_.store(false);
    bluetooth_input_listen_cancel_.store(false);
}

void PlayerEngine::startBluetoothInputListenWindow(int timeoutSeconds) {
    if (!bluetooth_manager_) {
        return;
    }

    if (timeoutSeconds <= 0) {
        timeoutSeconds = 30;
    }

    stopBluetoothInputListenWindow();

    bluetooth_input_listen_cancel_.store(false);
    bluetooth_input_listen_active_.store(true);

    bluetooth_input_listen_thread_ = std::thread([this, timeoutSeconds]() {
        bluetooth_manager_->enableBluetooth();
        bluetooth_manager_->setPassiveInputPairingMode(true);

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(timeoutSeconds);
        verboseLog(verbose_,
               "[PlayerEngine][BT][INPUT] passive listening window started (%ds)\n",
               timeoutSeconds);

        std::unordered_map<std::string, BluetoothManager::BluetoothDevice> previousDevices;
        std::unordered_set<std::string> acceptAttemptedAddresses;
        {
            const auto initialDevices = bluetooth_manager_->getKnownDevices();
            for (const auto& device : initialDevices) {
                previousDevices[device.address] = device;
            }
        }

        auto logExternalRequests = [this, &previousDevices, &acceptAttemptedAddresses]() {
            const auto currentDevices = bluetooth_manager_->getKnownDevices();
            std::unordered_map<std::string, BluetoothManager::BluetoothDevice> currentMap;

            for (const auto& device : currentDevices) {
                if (device.address.empty()) {
                    continue;
                }

                currentMap[device.address] = device;

                auto prevIt = previousDevices.find(device.address);
                if (prevIt == previousDevices.end()) {
                        verboseLog(verbose_,
                               "[PlayerEngine][BT][INPUT] External device request detected: name='%s' addr=%s paired=%s connected=%s\n",
                               device.name.empty() ? "<sans-nom>" : device.name.c_str(),
                               device.address.c_str(),
                               device.paired ? "yes" : "no",
                               device.connected ? "yes" : "no");
                    continue;
                }

                if (!device.paired &&
                    !device.connected &&
                    acceptAttemptedAddresses.find(device.address) == acceptAttemptedAddresses.end()) {
                    acceptAttemptedAddresses.insert(device.address);
                    const std::string inputPin = getBluetoothInputPinSnapshot();
                        verboseLog(verbose_,
                               "[PlayerEngine][BT][INPUT] Incoming pairing attempt observed: name='%s' addr=%s\n",
                               device.name.empty() ? "<sans-nom>" : device.name.c_str(),
                               device.address.c_str());
                    if (inputPin.size() == 6) {
                        bluetooth_manager_->acceptIncomingPairingWithPin(device.address, inputPin);
                    } else {
                        bluetooth_manager_->acceptIncomingPairingNoScan(device.address);
                    }
                }

                const auto& previous = prevIt->second;
                if (!previous.paired && device.paired) {
                        verboseLog(verbose_,
                               "[PlayerEngine][BT][INPUT] External pairing accepted: name='%s' addr=%s\n",
                               device.name.empty() ? "<sans-nom>" : device.name.c_str(),
                               device.address.c_str());
                }
                if (!previous.connected && device.connected) {
                        verboseLog(verbose_,
                               "[PlayerEngine][BT][INPUT] External connection established: name='%s' addr=%s\n",
                               device.name.empty() ? "<sans-nom>" : device.name.c_str(),
                               device.address.c_str());

                    savePreferredDeviceEntry("input", device.address, "input_name", device.name);
                    PlayerEvent event{PlayerEvent::BLUETOOTH_CONNECTED, 0, true, ""};
                    event.stringValue = device.address;
                    sendEvent(event);
                }
            }

            previousDevices.swap(currentMap);
        };

        while (running_.load() &&
               !bluetooth_input_listen_cancel_.load() &&
               std::chrono::steady_clock::now() < deadline) {
            logExternalRequests();
            std::this_thread::sleep_for(std::chrono::milliseconds(1000));
        }

        if (running_.load() && !bluetooth_input_listen_cancel_.load()) {
            verboseLog(verbose_,
                       "[PlayerEngine][BT][INPUT] passive listening window ended (%ds)\n",
                       timeoutSeconds);
        }

        bluetooth_manager_->setPassiveInputPairingMode(false);

        bluetooth_input_listen_active_.store(false);
    });
}

void PlayerEngine::run() {
    // Initialize components
    drive_ = new CDDrive();
    // La carte son n'est ouverte qu'à la lecture : une carte I2S n'admet qu'un utilisateur, et le
    // tuner ou le lecteur USB doivent pouvoir la prendre tant que le CD ne joue pas
    output_ = new AudioOutput(analog_audio_device_);

    player_ = new AudioPlayer(*drive_, *output_);
    player_->setVerbose(verbose_);
    loadVolume();
    applyVolume();

#if CDP_HAS_BLUEZ
    if (bluetooth_spp_server_) {
        const bool sppStarted = bluetooth_spp_server_->start([this](const std::string& rawCmd) {
            return handleSppRemoteCommand(rawCmd);
        }, 1);

        if (!sppStarted) {
            runtime_log::errorf("[PlayerEngine][SPP] RFCOMM server disabled (failed to start)");
        }
    }
#endif

#if CDP_OS_LINUX
    if (bluetooth_hid_host_listener_) {
        const std::string preferredInputName = loadPreferredDeviceEntry("input_name");
        const bool hidStarted = bluetooth_hid_host_listener_->start(
            [this](int keyCode, int keyValue, const std::string& deviceName) {
                if (keyValue != 1) {
                    return;
                }

                const auto it = hid_keycode_command_overrides_.find(keyCode);
                if (it == hid_keycode_command_overrides_.end()) {
                    return;
                }

                const char mapped = it->second;
                verboseLog(verbose_,
                           "[PlayerEngine][HID] device='%s' keyCode=%d -> '%c'\n",
                           deviceName.empty() ? "<unknown>" : deviceName.c_str(),
                           keyCode,
                           mapped);
                notifyRemoteCommand(mapped);
                executeCommand(mapped);
            },
            preferredInputName);

        if (!hidStarted) {
            runtime_log::errorf("[PlayerEngine][HID] host listener disabled (failed to start)");
        }
    }
#endif
    
    // Connecter l'adaptateur spectre au lecteur audio
    // Utiliser l'adaptateur externe si fourni par le plugin, sinon l'interne
    SpectrumLCDAdapter* adapter_to_use = activeSpectrumAdapter();
    if (adapter_to_use) {
        player_->setSpectrumAdapter(adapter_to_use);
    }
    
    // Setup callback for automatic track progression
    // La suite se décide sur le fil des commandes
    player_->setTrackEndCallback([this](int) { enqueue(kTrackEndEntry); });

#ifdef HAVE_GPIOD
    ir_remote_handler_ = std::make_unique<IRRemoteHandler>();
    if (!ir_remote_handler_->start([this](IRButton button) {
            const char cmd = IRRemoteHandler::mapButtonToCommand(button);
            if (cmd != '\0') {
                notifyRemoteCommand(cmd);
                executeCommand(cmd);
            } else {
                verboseLog(verbose_,
                           "[PlayerEngine][IR] recognized but unmapped button '%s' - starting learning mode\n",
                           IRRemoteHandler::buttonName(button).c_str());
                startIrLearning();
            }
        })) {
        runtime_log::errorf("[PlayerEngine][IR] remote handler disabled (failed to start)");
        ir_remote_handler_.reset();
    }
    if (ir_remote_handler_) {
        ir_remote_handler_->loadLearnedRemote();
        ir_remote_handler_->setUnknownRemoteCallback([this]() {
            verboseLog(verbose_, "[PlayerEngine][IR] unknown remote detected - starting learning mode\n");
            startIrLearning();
        });
    }
#endif

    // Main command loop
    while (running_) {
        if (!bluetooth_startup_bootstrap_done_.load()) {
            bool callbackReady = false;
            {
                std::lock_guard<std::mutex> lock(callback_mutex_);
                callbackReady = static_cast<bool>(event_callback_);
            }

            if (callbackReady && !bluetooth_startup_bootstrap_started_.exchange(true)) {
                bluetooth_startup_thread_ = std::thread([this]() {
                    performBluetoothStartupBootstrap();
                });
            }
        }

        int entry = 0;
        
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            
            if (queue_cv_.wait_for(lock, std::chrono::seconds(1),
                [this] { return !command_queue_.empty() || !running_; })) {
                
                if (!running_) {
                    break;
                }
                
                if (!command_queue_.empty()) {
                    entry = command_queue_.front();
                    command_queue_.pop();
                }
            }
        }
        
        if (entry == kStandbyEntry) {
            processStandby();
        } else if (entry == kReleaseAudioEntry) {
            // Après la veille : plus rien n'est en lecture
            if (player_) {
                player_->stop();
            }
            if (output_) {
                output_->close();
            }
        } else if (entry == kTrackEndEntry) {
            changeTrack(1, true);
        } else if (entry >= kSelectionEntry) {
            processBluetoothSelection(entry - kSelectionEntry);
        } else if (entry != 0) {
            processCommand(static_cast<char>(entry));
        }
        
        // Surveillance du lecteur. En lecture, un disque chargé n'est pas
        // interrogé : la requête pourrait gêner l'extraction audio
        if (detection_enabled_ && drive_ && !(cd_initialized_ && player_->isPlaying())) {
            const bool has_media = drive_->hasMedia(device_);

            if (has_media != last_media_present_) {
                runtime_log::infof("[CD] lecteur : %s", has_media ? "disque present" : "vide");
                last_media_present_ = has_media;
                // Disque jamais ouvert puis retiré : l'écran ne doit pas garder l'échec
                if (!has_media && !cd_initialized_ && open_failed_) {
                    open_failed_ = false;
                    sendEvent(PlayerEvent{PlayerEvent::CD_EJECTED, 0, false, ""});
                }
            }

            switch (media_watch_.poll(has_media, cd_initialized_)) {
                case cdp::MediaWatch::Action::Load:
                    processCommand('d');
                    if (!cd_initialized_) {
                        media_watch_.openFailed();
                    }
                    break;
                case cdp::MediaWatch::Action::Unload:
                    // Retrait par le bouton du lecteur
                    runtime_log::infof("[CD] disque retire du lecteur");
                    unloadDisc();
                    break;
                case cdp::MediaWatch::Action::None:
                    break;
            }
        }
    }
    
    // Cleanup
    if (bluetooth_spp_server_) {
        bluetooth_spp_server_->stop();
    }

    if (bluetooth_hid_host_listener_) {
        bluetooth_hid_host_listener_->stop();
    }

    if (cd_initialized_) {
        player_->stop();
        drive_->close();
    }
}

void PlayerEngine::sendMetadataEvent(const MusicBrainzDiscInfo& info) {
    PlayerEvent event{PlayerEvent::CD_METADATA, 0, true, ""};
    event.mbDiscId = info.discId;
    event.releaseId = info.releaseId;
    event.artist = info.artist;
    event.album = info.album;
    event.trackTitles = info.trackTitles;
    sendEvent(event);
}

namespace {

PlayerEvent::LookupStatus lookupStatus(MusicBrainzStatus status) {
    switch (status) {
        case MusicBrainzStatus::Searching: return PlayerEvent::LOOKUP_SEARCHING;
        case MusicBrainzStatus::Unreachable: return PlayerEvent::LOOKUP_UNREACHABLE;
        case MusicBrainzStatus::UnknownDisc: return PlayerEvent::LOOKUP_UNKNOWN_DISC;
        case MusicBrainzStatus::Rejected: return PlayerEvent::LOOKUP_REJECTED;
        case MusicBrainzStatus::None: break;
    }
    return PlayerEvent::LOOKUP_NONE;
}

} // namespace

void PlayerEngine::startMetadataLookup(const std::string& mbDiscId) {
    cancelMetadataLookup();
    if (mbDiscId.empty()) {
        return;
    }
    metadata_cancel_.store(false);
    try {
        metadata_thread_ = std::thread([this, mbDiscId]() {
            MusicBrainzClient client;
            const auto onStatus = [this](MusicBrainzStatus status) {
                PlayerEvent event{PlayerEvent::CD_LOOKUP_STATUS,
                                  static_cast<int>(lookupStatus(status)), false, ""};
                sendEvent(event);
            };
            const MusicBrainzDiscInfo info =
                client.queryDiscInfo(mbDiscId, &metadata_cancel_, onStatus);
            if (info.found && !metadata_cancel_.load()) {
                sendMetadataEvent(info);
            }
        });
    } catch (const std::system_error& e) {
        runtime_log::errorf("[PlayerEngine] metadata lookup thread failed: %s", e.what());
    }
}

void PlayerEngine::cancelMetadataLookup() {
    metadata_cancel_.store(true);
    if (metadata_thread_.joinable()) {
        metadata_thread_.join();
    }
}

void PlayerEngine::unloadDisc() {
    cancelMetadataLookup();
    if (!cd_initialized_) {
        return;
    }
    player_->stop();
    drive_->close();
    cd_initialized_ = false;
    PlayerEvent event{PlayerEvent::CD_EJECTED, 0, false, ""};
    event.discId.clear();
    event.trackCount = 0;
    event.trackDurations.clear();
    sendEvent(event);
}

// Appareil éteint. Sans événement : l'écran de l'interface s'éteint de lui-même,
// et ne doit pas afficher "NO DISC" pendant ce temps
void PlayerEngine::processStandby() {
    if (detection_enabled_) {
        runtime_log::infof("[CD] mise en veille");
    }
    detection_enabled_ = false;
    cancelMetadataLookup();
    if (cd_initialized_) {
        player_->stop();
        drive_->close();
        cd_initialized_ = false;
    }
    // Veille par le bouton marche : la carte est rendue aux autres appareils
    if (output_) {
        output_->close();
    }
    media_watch_ = cdp::MediaWatch();
    last_media_present_ = false;
    open_failed_ = false;
    std::lock_guard<std::mutex> lock(callback_mutex_);
    disc_state_.record(PlayerEvent{PlayerEvent::CD_EJECTED, 0, false, ""});
}

// L'interface doit savoir pourquoi rien ne s'affiche
void PlayerEngine::reportOpenFailure() {
    if (!drive_->hasMedia(device_)) {
        open_failed_ = false;
        sendEvent(PlayerEvent{PlayerEvent::CD_EJECTED, 0, false, ""});   // "NO DISC"
        return;
    }
    PlayerEvent::LookupStatus reason = PlayerEvent::LOOKUP_DRIVE_UNREADABLE;
    if (drive_->accessDenied()) {
        reason = CDDrive::remoteSession() ? PlayerEvent::LOOKUP_DRIVE_REMOTE
                                          : PlayerEvent::LOOKUP_DRIVE_DENIED;
        if (!open_failed_ && reason == PlayerEvent::LOOKUP_DRIVE_REMOTE) {
            runtime_log::warningf(
                "[CD] session Bureau a distance : Windows refuse l'acces direct au lecteur "
                "(strategie 'Acces au stockage amovible', AllowRemoteDASD)");
        }
    }
    open_failed_ = true;
    sendEvent(PlayerEvent{PlayerEvent::CD_LOOKUP_STATUS, static_cast<int>(reason), false, ""});
}

void PlayerEngine::processCommand(char cmd) {
    if (cmd == '\n' || cmd == '\r') {
        return;
    }

    const char normalizedCmd = normalizeBluetoothCommand(cmd);

    if (normalizedCmd == kCmdBluetoothScanInput || normalizedCmd == kLegacyCmdBluetoothScanInput) {
        verboseLog(verbose_,
               "[PlayerEngine][BT][CMD] received scan-input cmd='%c' normalized='%c'\n",
               cmd,
               normalizedCmd);
    }

    // Command-level diagnostics intentionally kept minimal in production.
    
        switch (normalizedCmd) {
        case 'd':
            if (!detection_enabled_) {
                detection_enabled_ = true;
                runtime_log::infof("[CD] detection demandee");
            }
            if (cd_initialized_) {
                // Déjà chargé : le redire à l'interface, qui a pu l'oublier
                std::lock_guard<std::mutex> lock(callback_mutex_);
                disc_state_.replay(event_callback_);
            } else {
                if (drive_->open(device_)) {
                    cd_initialized_ = true;
                    open_failed_ = false;
                    order_.reset();
                    
                    // Métadonnées : seul le cache est lu ici, le réseau passe
                    // par un thread dédié pour ne pas bloquer les commandes
                    const std::string mbDiscId =
                        MusicBrainzClient::calculateDiscId(drive_->getMusicBrainzToc());
                    runtime_log::infof("[CD] disque ouvert : %d pistes, identifiant %s",
                                       drive_->getTrackCount(), mbDiscId.c_str());
                    MusicBrainzDiscInfo mb_info;
                    const bool cached = MusicBrainzClient::loadFromCache(mbDiscId, mb_info);

                    // Send CD_INSERTED event with discid, track count, durations
                    // Also include album/artist and track titles if available so the first message has them
                    PlayerEvent event{PlayerEvent::CD_INSERTED, 0, true, ""};
                    event.discId = drive_->getDiscId();
                    event.trackCount = drive_->getTrackCount();
                    event.trackDurations = drive_->getTrackDurations();
                    if (cached) {
                        runtime_log::infof("[CD] fiche lue dans le cache");
                        event.mbDiscId = mb_info.discId;
                        event.releaseId = mb_info.releaseId;
                        event.artist = mb_info.artist;
                        event.album = mb_info.album;
                        event.trackTitles = mb_info.trackTitles;
                    }
                    sendEvent(event);

                    if (cached) {
                        sendMetadataEvent(mb_info);
                    } else {
                        startMetadataLookup(mbDiscId);
                    }
                } else {
                    runtime_log::warningf("[CD] ouverture du disque impossible");
                    reportOpenFailure();
                }
            }
            break;

        case 'e':
            runtime_log::infof("[CD] ejection demandee (disque charge : %s)",
                               cd_initialized_ ? "oui" : "non");
            cancelMetadataLookup();
            if (cd_initialized_) {
                player_->stop();
            }
            drive_->eject();
            unloadDisc();
            break;
            
        case 'p':
            if (!cd_initialized_) {
                verboseLog(verbose_, "[PlayerEngine]   CD not initialized, detecting CD first...\n");
                processCommand('d');  // Auto-detect CD first
                if (!cd_initialized_) {
                    runtime_log::warningf("[PlayerEngine]   No CD detected, cannot play");
                    break;
                }
            }
            if (!player_->isPlaying() && !player_->isPaused()) {
                // Démarrer l'analyseur de spectre (utiliser external si disponible)
                SpectrumLCDAdapter* activeAdapter = activeSpectrumAdapter();
                if (activeAdapter) {
                    activeAdapter->start();
                }
                // La piste choisie à l'arrêt ; 1 après l'arrêt ou un nouveau disque
                player_->play(player_->getCurrentTrack());
                PlayerEvent event{PlayerEvent::PLAY_STATE_CHANGED, player_->getCurrentTrack(),
                                  true, ""};
                event.discId.clear();
                event.trackCount = drive_ ? drive_->getTrackCount() : 0;
                event.trackDurations.clear();
                event.currentTime = player_->getCurrentTime();
                sendEvent(event);
            } else if (player_->isPlaying()) {
                // Arrêter l'analyseur de spectre en pause (utiliser external si disponible)
                SpectrumLCDAdapter* activeAdapter = activeSpectrumAdapter();
                if (activeAdapter) {
                    activeAdapter->stop();
                }
                player_->pause();
                PlayerEvent event{PlayerEvent::PLAY_STATE_CHANGED, player_->getCurrentTrack(), false, ""};
                event.discId.clear();
                event.trackCount = drive_ ? drive_->getTrackCount() : 0;
                event.trackDurations.clear();
                event.currentTime = player_->getCurrentTime();
                sendEvent(event);
            } else if (player_->isPaused()) {
                // Redémarrer l'analyseur de spectre (utiliser external si disponible)
                SpectrumLCDAdapter* activeAdapter = activeSpectrumAdapter();
                if (activeAdapter) {
                    activeAdapter->start();
                }
                player_->resume();
                PlayerEvent event{PlayerEvent::PLAY_STATE_CHANGED, player_->getCurrentTrack(), true, ""};
                event.discId.clear();
                event.trackCount = drive_ ? drive_->getTrackCount() : 0;
                event.trackDurations.clear();
                event.currentTime = player_->getCurrentTime();
                sendEvent(event);
            }
            break;
            
        case 's':
        {
            // Arrêter l'analyseur de spectre (utiliser external si disponible)
            SpectrumLCDAdapter* activeAdapter = activeSpectrumAdapter();
            if (activeAdapter) {
                activeAdapter->stop();
            }
            player_->stop();
            PlayerEvent event{PlayerEvent::PLAY_STATE_CHANGED, 0, false, ""};
            event.discId.clear();
            event.trackCount = drive_ ? drive_->getTrackCount() : 0;
            event.trackDurations.clear();
            event.currentTime = player_->getCurrentTime();
            sendEvent(event);
            break;
        }
            
        case '+':
        case '-':
        case 'm':
        {
            // Telecommande : volume par pas de 5, muet bascule ; un reglage
            // au-dessus de zero leve le muet
            int requested = 0;
            if (normalizedCmd == 'm') {
                muted_ = !muted_;
            } else {
                const int step = normalizedCmd == '+' ? kRemoteVolumeStep : -kRemoteVolumeStep;
                volume_ = std::clamp(volume_.load() + step, 0, 100);
                muted_ = false;
                requested = step;
            }
            applyVolume();
            saveVolume();
            PlayerEvent event{PlayerEvent::VOLUME_CHANGED, volume_, muted_, ""};
            event.volumeStep = requested;
            sendEvent(event);
            break;
        }

        case 'n':
            changeTrack(1, false);
            break;
            
        case 'b':
            changeTrack(-1, false);
            break;
            
        case kCmdBluetoothToggle:
        case kLegacyCmdBluetoothToggle:
        {
            // Toggle Bluetooth on/off
            bluetooth_enabled_ = !bluetooth_enabled_;
            
            if (bluetooth_enabled_) {
                // Try to connect to preferred device if exists
                std::string preferredDevice = loadPreferredDeviceEntry("output");
                
                if (!preferredDevice.empty()) {
                    // Try to connect to preferred device
                    if (bluetooth_manager_.get()->connectDevice(preferredDevice)) {
                        routeAudioToBluetooth(preferredDevice, "toggle-on-preferred-output");
                        PlayerEvent event{PlayerEvent::BLUETOOTH_CONNECTED, 0, true, ""};
                        event.stringValue = preferredDevice;
                        sendEvent(event);
                    } else {
                        runtime_log::errorf("[PlayerEngine][BT] Preferred output connect failed, keeping passive mode (no auto list).");
                    }
                } else {
                    verboseLog(verbose_,
                               "[PlayerEngine][BT] No preferred output, passive mode enabled (no auto list).\n");
                }
            } else {
                // Disconnect Bluetooth
                std::string preferredDevice = loadPreferredDeviceEntry("output");
                if (!preferredDevice.empty()) {
                    bluetooth_manager_.get()->disconnectDevice(preferredDevice);
                }
                routeAudioToAnalog("toggle-off");
                
                PlayerEvent event{PlayerEvent::BLUETOOTH_DISCONNECTED, 0, false, ""};
                sendEvent(event);
            }
            break;
        }
        
        case kCmdBluetoothScanInput:
        case kLegacyCmdBluetoothScanInput:
        {
            // Start input listening window (no popup list): up to 30s or until connection
            bluetooth_manager_.get()->enableBluetooth();
            bluetooth_scan_mode_ = BluetoothScanMode::Input;
            verboseLog(verbose_, "[PlayerEngine][BT][INPUT] scan_mode=Input\n");
            last_bluetooth_scan_devices_.clear();
            startBluetoothInputListenWindow(30);
            break;
        }

        case kCmdBluetoothInputPinSubmit:
        {
            loadBluetoothInputPinFromCache();
            const std::string pin = getBluetoothInputPinSnapshot();
                verboseLog(verbose_,
                       "[PlayerEngine][BT][INPUT] PIN updated from cache (len=%zu)\n",
                       pin.size());
            break;
        }

        case kCmdBluetoothScanOutput:
        case kLegacyCmdBluetoothScanOutput:
        {
            // Initialize Bluetooth scan and show output device list
            bluetooth_manager_.get()->enableBluetooth();
            std::vector<BluetoothManager::BluetoothDevice> devices = bluetooth_manager_.get()->scanOutputDevices(10);
            verboseLog(verbose_, "[PlayerEngine] Bluetooth output scan: %zu appareil(s)\n", devices.size());

            bluetooth_scan_mode_ = BluetoothScanMode::Output;
            last_bluetooth_scan_devices_.clear();
            for (const auto& dev : devices) {
                BluetoothDeviceInfo info;
                info.name = dev.name;
                info.address = dev.address;
                info.paired = dev.paired;
                info.connected = dev.connected;
                last_bluetooth_scan_devices_.push_back(info);
            }

            for (size_t index = 0; index < last_bluetooth_scan_devices_.size(); ++index) {
                const auto& item = last_bluetooth_scan_devices_[index];
                verboseLog(verbose_,
                           "[PlayerEngine][BT][OUTPUT][%zu] name='%s' addr=%s paired=%s connected=%s\n",
                           index,
                           item.name.empty() ? "<sans-nom>" : item.name.c_str(),
                           item.address.c_str(),
                           item.paired ? "yes" : "no",
                           item.connected ? "yes" : "no");
            }

            sendBluetoothDeviceListEvent(last_bluetooth_scan_devices_);
            break;
        }

        case kCmdBluetoothCancelSelection:
        {
            routeAudioToAnalog("cancel-selection");
            PlayerEvent event{PlayerEvent::BLUETOOTH_DISCONNECTED, 0, false, ""};
            event.stringValue = "cancelled";
            sendEvent(event);
            break;
        }

        case 'w':
            break;

        case 'l':
        case 'L':
            startIrLearning();
            break;

        case 'v':
        case 'V':
            commitIrLearning();
            break;

        case 'c':
        case 'C':
            cancelIrLearning();
            break;

        default:
            // Anciennes commandes 'A'..'Z' pour les lettres sans autre sens
            if (normalizedCmd >= kCmdBluetoothSelectBase &&
                normalizedCmd < static_cast<char>(kCmdBluetoothSelectBase + kCmdBluetoothMaxSelectable)) {
                processBluetoothSelection(normalizedCmd - kCmdBluetoothSelectBase);
            }
            break;
    }
}

void PlayerEngine::processBluetoothSelection(int selectedIndex) {
    if (selectedIndex < 0 ||
        selectedIndex >= static_cast<int>(last_bluetooth_scan_devices_.size())) {
        PlayerEvent event{PlayerEvent::PLAYER_ERROR, 0, false, "Bluetooth index invalide"};
        event.errorDomain = 1;
        sendEvent(event);
        return;
    }

    const BluetoothDeviceInfo& selected = last_bluetooth_scan_devices_[selectedIndex];
    if (selected.address.empty()) {
        PlayerEvent event{PlayerEvent::PLAYER_ERROR, 0, false, "Adresse Bluetooth vide"};
        event.errorDomain = 1;
        sendEvent(event);
        return;
    }

    bluetooth_manager_.get()->enableBluetooth();

    bool pairOk = selected.paired;
    bool connectOk = false;
    if (bluetooth_scan_mode_ == BluetoothScanMode::Output) {
        pairOk = bluetooth_manager_.get()->pairOutputDevice(selected.address);
        connectOk = pairOk && bluetooth_manager_.get()->connectOutputDevice(selected.address);
    } else {
        if (!pairOk) {
            verboseLog(verbose_,
                       "[PlayerEngine][BT][INPUT] skip auto-pair for %s (avoid PIN prompt)\n",
                       selected.address.c_str());
        }
        connectOk = bluetooth_manager_.get()->connectDevice(selected.address);
    }

    if (!connectOk && bluetooth_scan_mode_ == BluetoothScanMode::Input) {
        runtime_log::warningf("[PlayerEngine] Input connect failed, retry connect-only for %s",
                              selected.address.c_str());
        connectOk = bluetooth_manager_.get()->connectDevice(selected.address);
    }

    if (connectOk) {
        if (bluetooth_scan_mode_ == BluetoothScanMode::Output) {
            savePreferredDeviceEntry("output", selected.address);
            routeAudioToBluetooth(selected.address, "manual-output-selection");
        } else if (bluetooth_scan_mode_ == BluetoothScanMode::Input) {
            savePreferredDeviceEntry("input", selected.address, "input_name", selected.name);
        }

        PlayerEvent event{PlayerEvent::BLUETOOTH_CONNECTED, selectedIndex, true, ""};
        event.stringValue = selected.address;
        sendEvent(event);
    } else {
        if (bluetooth_scan_mode_ == BluetoothScanMode::Output) {
            removePreferredDeviceEntry("output");
            routeAudioToAnalog("output-selection-failed");
            runtime_log::errorf("[PlayerEngine][BT][CMD] Removed preferred output from cache after failure");
        } else if (bluetooth_scan_mode_ == BluetoothScanMode::Input) {
            removePreferredDeviceEntry("input", "input_name");
            runtime_log::errorf("[PlayerEngine][BT][CMD] Removed preferred input from cache after failure");
        }
        PlayerEvent event{PlayerEvent::PLAYER_ERROR, selectedIndex, false,
                          "Echec connexion Bluetooth"};
        event.stringValue = selected.address;
        event.errorDomain = 1;
        sendEvent(event);
    }
}

