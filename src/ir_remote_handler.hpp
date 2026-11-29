#ifndef IR_REMOTE_HANDLER_HPP
#define IR_REMOTE_HANDLER_HPP

#include <cstdint>
#include <vector>
#include <optional>
#include <functional>
#include <atomic>
#include <thread>
#include <chrono>
#include <string>
#include <unordered_map>
#include <mutex>

// NEC IR Frame structure
struct NecFrame {
    uint32_t raw = 0;
    uint16_t address = 0;
    uint8_t command = 0;
    bool is_repeat = false;
    bool valid = false;
};

// IR Remote Button enumeration
enum class IRButton {
    POWER,
    EJECT,
    DISC,
    FM,
    USB,
    SPEED_PLUS,
    PREVIOUS,
    PLAY,
    NEXT,
    SPEED_MINUS,
    AUDIO_PLUS,
    REPEAT,
    STOP,
    AUDIO_MINUS,
    SHUFFLE,
    MUTE,
    DIMMER,
    PROGRAM,
    EQ,
    CLOCK,
    SLEEP,
    UNKNOWN
};

// Callback function type for IR commands
using IRCommandCallback = std::function<void(IRButton button)>;

// Learning mode structures
enum class IRLearningStage {
    REQUIRED,   // Waiting for button press
    STEP,       // Learning a specific button (press captured)
    COMPLETED,  // All buttons learned
    FAILED,     // Learning failed or cancelled
    CANCELLED   // User cancelled
};

struct IRLearningEvent {
    IRLearningStage stage = IRLearningStage::REQUIRED;
    std::string button_name;          // Name of button being learned
    int step_index = 0;              // Current step (0-based)
    int total_steps = 0;             // Total buttons to learn
    // On COMPLETED: learned_map contains the captured mapping
    std::unordered_map<uint8_t, IRButton> learned_map;
    uint16_t learned_address = 0;    // NEC address of the learned remote
};

using IRLearningCallback = std::function<void(const IRLearningEvent& event)>;

// Called when a valid IR frame arrives from an address that matches no known remote.
using IRUnknownRemoteCallback = std::function<void()>;

/**
 * IR Remote Handler for NEC protocol decoding and command dispatching
 */
class IRRemoteHandler {
public:
    IRRemoteHandler(const std::string& gpio_chip = "/dev/gpiochip0", int gpio_line = 18);
    ~IRRemoteHandler();

    // Start/stop listening for IR signals
    bool start(IRCommandCallback callback);
    void stop();
    bool isRunning() const { return running_; }

    // Learning mode: learn a new remote.
    // Sequence is the list of IRButton values to learn (in order).
    // learningCallback is called for each step and on completion.
    void startLearning(const std::vector<IRButton>& sequence, IRLearningCallback learningCallback);
    void cancelLearning();

    // Commit learned mapping (called after user confirms Valider)
    bool commitLearnedRemote();

    // Map IR command to CD player action
    static char mapButtonToCommand(IRButton button);
    static IRButton mapCommandToButton(uint8_t cmd, uint16_t addr = 0x00A6);
    static std::string buttonName(IRButton button);

    // Default learning sequence
    static std::vector<IRButton> defaultLearningSequence();

    // Get/load learned command map from cache
    bool loadLearnedRemote();

    // Register a callback triggered when a frame from an unknown remote is received.
    void setUnknownRemoteCallback(IRUnknownRemoteCallback cb);

private:
    // NEC decoding logic
    static std::optional<NecFrame> decodeNec(const std::vector<int>& durations_us);
    static bool inRange(int value, int target, int tolerance);

    // GPIO polling thread
    static void* threadFunc(void* arg);
    void run();
    void decodeAndDispatch(const std::vector<int>& durations_us, NecFrame& last_frame);

    std::string gpio_chip_;
    int gpio_line_;
    std::atomic<bool> running_;
    std::thread polling_thread_;
    IRCommandCallback callback_;

    // GPIO request handle (void pointer to avoid gpiod dependency in header)
    void* gpiod_request_;
    void* gpiod_chip_;

    // Learning mode
    struct LearningState {
        bool active = false;
        std::vector<IRButton> sequence;
        IRLearningCallback callback;
        size_t next_step = 0;
        std::unordered_map<uint8_t, IRButton> captured;
        uint16_t address = 0;
        bool address_locked = false;
    };
    LearningState learning_;
    std::mutex learning_mutex_;

    // Learned command map (persisted)
    std::unordered_map<uint8_t, IRButton> learned_map_;
    uint16_t learned_address_ = 0;

    // Pending learning result, waiting for explicit user validation.
    std::unordered_map<uint8_t, IRButton> pending_learned_map_;
    uint16_t pending_learned_address_ = 0;
    bool has_pending_learning_ = false;

    // Anti-burst filter: ignore back-to-back identical commands within a short interval.
    uint8_t last_dispatched_command_ = 0;
    uint16_t last_dispatched_address_ = 0;
    std::chrono::steady_clock::time_point last_dispatch_time_{};
    bool has_last_dispatch_ = false;

    // Separate anti-burst state for learning mode captures.
    uint8_t last_learning_command_ = 0;
    uint16_t last_learning_address_ = 0;
    std::chrono::steady_clock::time_point last_learning_time_{};
    bool has_last_learning_capture_ = false;

    static constexpr int BURST_SUPPRESS_MS = 500;

    // Unknown remote trigger (auto-start learning)
    IRUnknownRemoteCallback unknown_remote_callback_;
    std::chrono::steady_clock::time_point last_unknown_trigger_time_{};
    bool has_unknown_trigger_ = false;

    static std::string learnedRemoteCachePath();
};

#endif // IR_REMOTE_HANDLER_HPP
