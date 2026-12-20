#include "ir_remote_handler.hpp"
#include "Debug.hpp"
#include "../core/platform_paths.h"
#include <gpiod.h>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <filesystem>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <nlohmann/json.hpp>
using json = nlohmann::json;

// IR command codes (NEC format)
static const struct {
    uint8_t cmd;
    IRButton button;
} IR_COMMAND_MAP[] = {
    {0x1C, IRButton::POWER},
    {0x53, IRButton::EJECT},
    {0x0E, IRButton::DISC},
    {0x0D, IRButton::FM},
    {0x38, IRButton::USB},
    {0x4A, IRButton::SPEED_PLUS},
    {0x92, IRButton::PREVIOUS},
    {0x44, IRButton::PLAY},
    {0x91, IRButton::NEXT},
    {0x4B, IRButton::SPEED_MINUS},
    {0x0A, IRButton::AUDIO_PLUS},
    {0x95, IRButton::REPEAT},
    {0x90, IRButton::STOP},
    {0x0B, IRButton::AUDIO_MINUS},
    {0x96, IRButton::SHUFFLE},
    {0x1E, IRButton::MUTE},
    {0x9E, IRButton::DIMMER},
    {0x97, IRButton::PROGRAM},
    {0xD7, IRButton::EQ},
    {0x9D, IRButton::CLOCK},
    {0x19, IRButton::SLEEP},
};

static constexpr int IR_CMD_MAP_SIZE = sizeof(IR_COMMAND_MAP) / sizeof(IR_COMMAND_MAP[0]);

static bool isKnownCommandCode(uint8_t cmd) {
    for (int i = 0; i < IR_CMD_MAP_SIZE; ++i) {
        if (IR_COMMAND_MAP[i].cmd == cmd) {
            return true;
        }
    }
    return false;
}

// IR address (standard for this remote)
static constexpr uint16_t IR_ADDRESS = 0x00A6;

IRRemoteHandler::IRRemoteHandler(const std::string& gpio_chip, int gpio_line)
    : gpio_chip_(gpio_chip)
    , gpio_line_(gpio_line)
    , running_(false)
    , callback_(nullptr)
    , gpiod_request_(nullptr)
    , gpiod_chip_(nullptr)
{
}

IRRemoteHandler::~IRRemoteHandler() {
    stop();
}

bool IRRemoteHandler::inRange(int value, int target, int tolerance) {
    return value >= (target - tolerance) && value <= (target + tolerance);
}

std::optional<NecFrame> IRRemoteHandler::decodeNec(const std::vector<int>& d) {
    // Repeat frame: 9ms low + 2.25ms high + 560us low.
    if (d.size() >= 3 && d.size() <= 5 &&
        inRange(d[0], 9000, 1200) &&
        inRange(d[1], 2250, 700) &&
        inRange(d[2], 560, 300)) {
        NecFrame f;
        f.is_repeat = true;
        f.valid = true;
        return f;
    }

    // Full frame: 9ms low + 4.5ms high + 32 bits (560 low + 560/1690 high).
    if (d.size() < 66) {
        return std::nullopt;
    }

    if (!inRange(d[0], 9000, 1200) || !inRange(d[1], 4500, 700)) {
        return std::nullopt;
    }

    uint32_t raw = 0;
    for (int bit = 0; bit < 32; ++bit) {
        const int low = d[2 + bit * 2];
        const int high = d[3 + bit * 2];

        if (!inRange(low, 560, 300)) {
            return std::nullopt;
        }

        if (inRange(high, 560, 350)) {
            // Bit = 0
        } else if (inRange(high, 1690, 500)) {
            raw |= (1u << bit);
        } else {
            return std::nullopt;
        }
    }

    const uint8_t addr = static_cast<uint8_t>(raw & 0xFFu);
    const uint8_t addr_inv = static_cast<uint8_t>((raw >> 8) & 0xFFu);
    const uint8_t cmd = static_cast<uint8_t>((raw >> 16) & 0xFFu);
    const uint8_t cmd_inv = static_cast<uint8_t>((raw >> 24) & 0xFFu);

    NecFrame frame;
    frame.raw = raw;
    frame.command = cmd;

    // Standard NEC: addr + ~addr, cmd + ~cmd.
    if (((addr ^ addr_inv) == 0xFFu) && ((cmd ^ cmd_inv) == 0xFFu)) {
        frame.address = addr;
        frame.valid = true;
        return frame;
    }

    // Extended NEC: 16-bit address, cmd + ~cmd.
    if ((cmd ^ cmd_inv) == 0xFFu) {
        frame.address = static_cast<uint16_t>(raw & 0xFFFFu);
        frame.valid = true;
        return frame;
    }

    return std::nullopt;
}

IRButton IRRemoteHandler::mapCommandToButton(uint8_t cmd, uint16_t addr) {
    // Check address
    if (addr != IR_ADDRESS) {
        return IRButton::UNKNOWN;
    }
    
    // Find command in map
    for (int i = 0; i < IR_CMD_MAP_SIZE; ++i) {
        if (IR_COMMAND_MAP[i].cmd == cmd) {
            return IR_COMMAND_MAP[i].button;
        }
    }
    
    return IRButton::UNKNOWN;
}

char IRRemoteHandler::mapButtonToCommand(IRButton button) {
    // Map IR buttons to CD player commands
    switch (button) {
        case IRButton::POWER:         return 'w';  // Power de l'interface (hors plage A..Z)
        case IRButton::PLAY:          return 'p';  // Play/Pause
        case IRButton::STOP:          return 's';  // Stop
        case IRButton::NEXT:          return 'n';  // Next track
        case IRButton::PREVIOUS:      return 'b';  // Previous track (back)
        case IRButton::EJECT:         return 'e';  // Eject
        case IRButton::DISC:          return 'd';  // Disc (load)
        // Audio controls - not directly mapped to CD player commands
        case IRButton::AUDIO_PLUS:    return '+';  // Volume up (future)
        case IRButton::AUDIO_MINUS:   return '-';  // Volume down (future)
        case IRButton::MUTE:          return 'm';  // Mute (future)
        // Other controls
        case IRButton::FM:
        case IRButton::USB:
        case IRButton::SPEED_PLUS:
        case IRButton::SPEED_MINUS:
        case IRButton::REPEAT:
        case IRButton::SHUFFLE:
        case IRButton::DIMMER:
        case IRButton::PROGRAM:
        case IRButton::EQ:
        case IRButton::CLOCK:
        case IRButton::SLEEP:
        case IRButton::UNKNOWN:
        default:
            return '\0';  // Unknown command
    }
}

namespace {

long long steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool onRaspberry() {
    std::ifstream in("/proc/device-tree/model");
    std::string model;
    std::getline(in, model);
    return model.find("Raspberry Pi") != std::string::npos;
}

// Premier /dev/lircN porté par un périphérique USB (le CEC du HDMI en crée un aussi)
int openUsbLirc() {
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/lirc", ec)) {
        const std::string real = std::filesystem::canonical(entry.path(), ec).string();
        if (!ec && real.find("/usb") != std::string::npos) {
            const std::string device = "/dev/" + entry.path().filename().string();
            const int fd = ::open(device.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd >= 0) {
                return fd;
            }
        }
    }
    return -1;
}

// Entrée GPIO avec rappel vers la masse ; nullptr si la puce ou la ligne ne sont pas disponibles
gpiod_line_request* requestIrLine(const std::string& chip_path, unsigned int line) {
    gpiod_chip* chip = gpiod_chip_open(chip_path.c_str());
    if (!chip) {
        return nullptr;
    }
    gpiod_line_settings* settings = gpiod_line_settings_new();
    gpiod_line_config* line_cfg = gpiod_line_config_new();
    gpiod_request_config* req_cfg = gpiod_request_config_new();
    gpiod_line_request* request = nullptr;
    if (settings && line_cfg && req_cfg &&
        gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_INPUT) == 0 &&
        gpiod_line_settings_set_bias(settings, GPIOD_LINE_BIAS_PULL_DOWN) == 0 &&
        gpiod_line_config_add_line_settings(line_cfg, &line, 1, settings) == 0) {
        gpiod_request_config_set_consumer(req_cfg, "ir-remote-handler");
        request = gpiod_chip_request_lines(chip, req_cfg, line_cfg);
    }
    gpiod_line_settings_free(settings);
    gpiod_line_config_free(line_cfg);
    gpiod_request_config_free(req_cfg);
    gpiod_chip_close(chip);     // la demande de ligne reste valable
    return request;
}

} // namespace

bool IRRemoteHandler::sensorPresent() const {
    if (usb_open_) {
        return true;
    }
    const long long seen = last_idle_high_ms_;
    return seen >= 0 && steadyMs() - seen < 1000;
}

void* IRRemoteHandler::threadFunc(void* arg) {
    IRRemoteHandler* self = static_cast<IRRemoteHandler*>(arg);
    self->run();
    return nullptr;
}

void IRRemoteHandler::decodeAndDispatch(const std::vector<int>& durations_us, NecFrame& last_frame) {
    const auto decoded = decodeNec(durations_us);
    if (!decoded.has_value() || !decoded->valid) {
        return;
    }

    const NecFrame& frame = *decoded;

    // Ignore NEC repeat frames so a long press is treated as a single press.
    if (frame.is_repeat) {
        return;
    }

    // Process new frame
    last_frame = frame;

    // --- Learning mode ---
    {
        std::lock_guard<std::mutex> lock(learning_mutex_);
        if (learning_.active) {
            // Lock address on first capture
            if (!learning_.address_locked) {
                learning_.address = frame.address;
                learning_.address_locked = true;
            } else if (frame.address != learning_.address) {
                // Different remote – ignore
                return;
            }

            const uint8_t cmd = frame.command;
            const auto now = std::chrono::steady_clock::now();
            if (has_last_learning_capture_ &&
                cmd == last_learning_command_ &&
                frame.address == last_learning_address_) {
                const auto elapsed_ms =
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - last_learning_time_).count();
                if (elapsed_ms < BURST_SUPPRESS_MS) {
                    return;
                }
            }

            const size_t step = learning_.next_step;
            if (step >= learning_.sequence.size()) {
                return;
            }

            // While learning with the standard remote, ignore unsupported/unknown keys
            // so accidental presses do not advance the sequence.
            if (frame.address == IR_ADDRESS && !isKnownCommandCode(cmd)) {
                return;
            }

            IRButton btn = learning_.sequence[step];
            learning_.captured[cmd] = btn;
            learning_.next_step++;
            last_learning_command_ = cmd;
            last_learning_address_ = frame.address;
            last_learning_time_ = now;
            has_last_learning_capture_ = true;

            if (learning_.callback) {
                IRLearningEvent ev;
                if (learning_.next_step < learning_.sequence.size()) {
                    ev.stage = IRLearningStage::STEP;
                    ev.button_name = buttonName(learning_.sequence[learning_.next_step]);
                    ev.step_index = static_cast<int>(learning_.next_step);
                } else {
                    ev.stage = IRLearningStage::COMPLETED;
                    ev.button_name.clear();
                    ev.step_index = static_cast<int>(learning_.sequence.size());
                    ev.learned_map = learning_.captured;
                    ev.learned_address = learning_.address;
                    // Stash pending map for commitLearnedRemote().
                    pending_learned_map_ = learning_.captured;
                    pending_learned_address_ = learning_.address;
                    has_pending_learning_ = true;
                    learning_.active = false;
                }
                ev.total_steps = static_cast<int>(learning_.sequence.size());
                learning_.callback(ev);
            }
            return;
        }
    }

    // --- Normal dispatch ---
    {
        // Resolve button from learned map or default map
        IRButton button = IRButton::UNKNOWN;
        if (!learned_map_.empty() && frame.address == learned_address_) {
            auto it = learned_map_.find(frame.command);
            if (it != learned_map_.end()) {
                button = it->second;
            }
        } else {
            button = mapCommandToButton(frame.command, frame.address);
        }

        if (button != IRButton::UNKNOWN && callback_) {
            const auto now = std::chrono::steady_clock::now();

            if (has_last_dispatch_ &&
                frame.command == last_dispatched_command_ &&
                frame.address == last_dispatched_address_) {
                const auto elapsed_ms =
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - last_dispatch_time_).count();
                if (elapsed_ms < BURST_SUPPRESS_MS) {
                    return;
                }
            }

            last_dispatched_command_ = frame.command;
            last_dispatched_address_ = frame.address;
            last_dispatch_time_ = now;
            has_last_dispatch_ = true;
            callback_(button);

        } else if (button == IRButton::UNKNOWN && unknown_remote_callback_) {
            const auto now = std::chrono::steady_clock::now();
            if (!has_unknown_trigger_ ||
                std::chrono::duration_cast<std::chrono::milliseconds>(
                    now - last_unknown_trigger_time_).count() >= BURST_SUPPRESS_MS) {
                last_unknown_trigger_time_ = now;
                has_unknown_trigger_ = true;
                unknown_remote_callback_();
            }
        }
    }
}

void IRRemoteHandler::run() {
    // Plusieurs broches proposées : celle qu'un récepteur tient à l'état haut
    const std::vector<int> lines = irGpioLines();
    if (lines.size() > 1 && onRaspberry()) {
        bool found = false;
        for (const int line : lines) {
            gpiod_line_request* probe = requestIrLine(gpio_chip_, static_cast<unsigned int>(line));
            if (!probe) {
                continue;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            found = gpiod_line_request_get_value(probe, static_cast<unsigned int>(line)) == 1;
            gpiod_line_request_release(probe);
            if (found) {
                gpio_line_ = line;
                break;
            }
        }
        std::fprintf(stderr, found ? "[IR] recepteur detecte sur GPIO%d\n"
                                   : "[IR] aucun recepteur detecte, ecoute de GPIO%d\n", gpio_line_);
    }
    const unsigned int line_index = static_cast<unsigned int>(gpio_line_);
    gpiod_line_request* request = requestIrLine(gpio_chip_, line_index);
    if (!request) {
        ERROR_PRINT("IR: Failed to request GPIO line %d (%s)\n", gpio_line_, std::strerror(errno));
    } else {
        DEBUG_PRINT("IR: Listening on " << gpio_chip_ << " line " << gpio_line_);
    }
    // La présence ne se devine sur GPIO que sur Raspberry : ailleurs la ligne a un autre usage
    const bool detect_gpio = request && onRaspberry();

    std::vector<int> durations_us;
    durations_us.reserve(100);
    std::vector<int> usb_durations_us;

    bool in_frame = false;
    std::chrono::steady_clock::time_point last_edge_time = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point next_usb_read{};
    std::chrono::steady_clock::time_point next_usb_search{};
    NecFrame last_frame;
    int usb = -1;

    int last_value = request ? gpiod_line_request_get_value(request, line_index) : 1;

    while (running_) {
        const auto now = std::chrono::steady_clock::now();

        // Récepteur USB, branché à tout moment : le noyau garde les durées entre deux lectures
        if (usb < 0 && now >= next_usb_search) {
            next_usb_search = now + std::chrono::seconds(2);
            usb = openUsbLirc();
            usb_open_ = usb >= 0;
            usb_durations_us.clear();
        }
        if (usb >= 0 && now >= next_usb_read) {
            next_usb_read = now + std::chrono::milliseconds(10);
            uint32_t samples[64];
            ssize_t got;
            while ((got = ::read(usb, samples, sizeof(samples))) > 0) {
                for (ssize_t i = 0; i < got / static_cast<ssize_t>(sizeof(uint32_t)); ++i) {
                    if (irLircFeed(samples[i], usb_durations_us)) {
                        decodeAndDispatch(usb_durations_us, last_frame);
                        usb_durations_us.clear();
                    }
                }
            }
            if (got == 0 || (got < 0 && errno != EAGAIN && errno != EINTR)) {
                ::close(usb);       // débranché
                usb = -1;
                usb_open_ = false;
            }
        }

        if (!request) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        const int current_value = gpiod_line_request_get_value(request, line_index);
        if (current_value < 0) {
            ERROR_PRINT("IR: GPIO read error");
            gpiod_line_request_release(request);
            request = nullptr;
            continue;
        }
        if (detect_gpio && current_value == 1) {
            last_idle_high_ms_ = steadyMs();
        }

        if (current_value != last_value) {
            if (!in_frame) {
                // IR receiver modules are idle-high, pull low on carrier burst
                if (current_value == 0) {
                    in_frame = true;
                    durations_us.clear();
                    last_edge_time = now;
                }
            } else {
                const int delta_us = static_cast<int>(
                    std::chrono::duration_cast<std::chrono::microseconds>(now - last_edge_time)
                        .count());
                last_edge_time = now;

                if (delta_us > 12000 && !durations_us.empty()) {
                    decodeAndDispatch(durations_us, last_frame);
                    durations_us.clear();
                }

                durations_us.push_back(delta_us);
                if (durations_us.size() > 140) {
                    durations_us.clear();
                    in_frame = false;
                }
            }

            last_value = current_value;
        } else if (in_frame) {
            const int idle_us = static_cast<int>(
                std::chrono::duration_cast<std::chrono::microseconds>(now - last_edge_time)
                    .count());
            if (idle_us > 20000) {
                decodeAndDispatch(durations_us, last_frame);
                durations_us.clear();
                in_frame = false;
            }
        }

        std::this_thread::sleep_for(std::chrono::microseconds(50));
    }

    if (request) {
        gpiod_line_request_release(request);
    }
    if (usb >= 0) {
        ::close(usb);
    }
    usb_open_ = false;
    DEBUG_PRINT("IR: Stopped");
}

void IRRemoteHandler::setUnknownRemoteCallback(IRUnknownRemoteCallback cb) {
    unknown_remote_callback_ = std::move(cb);
}

bool IRRemoteHandler::start(IRCommandCallback callback) {
    if (running_) {
        return true;
    }

    callback_ = callback;
    running_ = true;

    try {
        polling_thread_ = std::thread(threadFunc, this);
        return true;
    } catch (const std::exception& e) {
        ERROR_PRINT("IR: Failed to start thread: %s\n", e.what());
        running_ = false;
        return false;
    }
}

void IRRemoteHandler::stop() {
    if (!running_) {
        return;
    }

    running_ = false;
    
    if (polling_thread_.joinable()) {
        polling_thread_.join();
    }
}

// --- Learning mode ---

std::string IRRemoteHandler::buttonName(IRButton button) {
    switch (button) {
        case IRButton::POWER:       return "Marche/Arret";
        case IRButton::EJECT:       return "Ejecter";
        case IRButton::DISC:        return "Disque";
        case IRButton::FM:          return "FM";
        case IRButton::USB:         return "USB";
        case IRButton::SPEED_PLUS:  return "Vitesse +";
        case IRButton::PREVIOUS:    return "Precedent";
        case IRButton::PLAY:        return "Lecture / Pause";
        case IRButton::NEXT:        return "Suivant";
        case IRButton::SPEED_MINUS: return "Vitesse -";
        case IRButton::AUDIO_PLUS:  return "Volume +";
        case IRButton::REPEAT:      return "Repeter";
        case IRButton::STOP:        return "Stop";
        case IRButton::AUDIO_MINUS: return "Volume -";
        case IRButton::SHUFFLE:     return "Aleatoire";
        case IRButton::MUTE:        return "Muet";
        case IRButton::DIMMER:      return "Luminosite";
        case IRButton::PROGRAM:     return "Programme";
        case IRButton::EQ:          return "Egaliseur";
        case IRButton::CLOCK:       return "Horloge";
        case IRButton::SLEEP:       return "Veille";
        default:                    return "Inconnu";
    }
}

std::vector<IRButton> IRRemoteHandler::defaultLearningSequence() {
    return {
        IRButton::PLAY,
        IRButton::STOP,
        IRButton::NEXT,
        IRButton::PREVIOUS,
        IRButton::EJECT,
        IRButton::AUDIO_PLUS,
        IRButton::AUDIO_MINUS,
        IRButton::MUTE,
        IRButton::POWER,
    };
}

void IRRemoteHandler::startLearning(const std::vector<IRButton>& sequence, IRLearningCallback cb) {
    std::lock_guard<std::mutex> lock(learning_mutex_);
    learning_.active = true;
    learning_.sequence = sequence;
    learning_.callback = cb;
    learning_.next_step = 0;
    learning_.captured.clear();
    learning_.address = 0;
    learning_.address_locked = false;
    pending_learned_map_.clear();
    pending_learned_address_ = 0;
    has_pending_learning_ = false;
    has_last_learning_capture_ = false;

    // Emit first REQUIRED event
    if (cb && !sequence.empty()) {
        IRLearningEvent ev;
        ev.stage = IRLearningStage::REQUIRED;
        ev.button_name = buttonName(sequence[0]);
        ev.step_index = 0;
        ev.total_steps = static_cast<int>(sequence.size());
        cb(ev);
    }
}

void IRRemoteHandler::cancelLearning() {
    IRLearningCallback cb;
    bool learningWasActive = false;
    {
        std::lock_guard<std::mutex> lock(learning_mutex_);
        pending_learned_map_.clear();
        pending_learned_address_ = 0;
        has_pending_learning_ = false;
        if (!learning_.active) {
            return;
        }
        learningWasActive = true;
        cb = learning_.callback;
        learning_.active = false;
    }
    if (learningWasActive && cb) {
        IRLearningEvent ev;
        ev.stage = IRLearningStage::CANCELLED;
        ev.total_steps = static_cast<int>(learning_.sequence.size());
        cb(ev);
    }
}

std::string IRRemoteHandler::learnedRemoteCachePath() {
    return cdp::pathToUtf8(cdp::cacheFile("ir_learned_remote.json"));
}

bool IRRemoteHandler::commitLearnedRemote() {
    if (!has_pending_learning_ || pending_learned_map_.empty()) {
        return false;
    }

    json obj;
    obj["address"] = pending_learned_address_;
    json commands = json::object();
    for (const auto& kv : pending_learned_map_) {
        commands[std::to_string(kv.first)] = static_cast<int>(kv.second);
    }
    obj["commands"] = commands;

    const std::string path = learnedRemoteCachePath();
    std::ofstream out(path);
    if (!out.is_open()) {
        return false;
    }
    out << obj.dump(2);

    learned_map_ = pending_learned_map_;
    learned_address_ = pending_learned_address_;
    pending_learned_map_.clear();
    pending_learned_address_ = 0;
    has_pending_learning_ = false;
    return true;
}

bool IRRemoteHandler::loadLearnedRemote() {
    const std::string path = learnedRemoteCachePath();
    std::ifstream in(path);
    if (!in.is_open()) {
        return false;
    }
    try {
        json obj;
        in >> obj;
        if (!obj.contains("address") || !obj.contains("commands")) return false;
        learned_address_ = obj["address"].get<uint16_t>();
        learned_map_.clear();
        for (const auto& [key, val] : obj["commands"].items()) {
            uint8_t cmd = static_cast<uint8_t>(std::stoi(key));
            IRButton btn = static_cast<IRButton>(val.get<int>());
            learned_map_[cmd] = btn;
        }
        return true;
    } catch (...) {
        return false;
    }
}
