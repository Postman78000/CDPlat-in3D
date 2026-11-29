#ifndef CDPLAYER_THREAD_H
#define CDPLAYER_THREAD_H

#include <pthread.h>
#include <atomic>
#include <queue>
#include <mutex>
#include <condition_variable>

// Forward declarations
class CDDrive;
class AudioOutput;
class AudioPlayer;

/**
 * Thread wrapper for CD Player that receives keyboard events
 * and controls CD playback
 */
class CDPlayerThread {
public:
    CDPlayerThread();
    ~CDPlayerThread();
    
    // Thread control
    bool start();
    void stop();
    bool isRunning() const { return running_; }
    bool isInitialized() const { return initialized_; }
    
    // Send keyboard events to the player thread
    void sendKeyEvent(char key);
    
private:
    static void* threadFunc(void* arg);
    void run();
    void processCommand(char cmd);
    
    pthread_t thread_;
    std::atomic<bool> running_;
    std::atomic<bool> initialized_;
    std::atomic<bool> cd_initialized_;
    
    // Command queue with thread-safe access
    std::queue<char> command_queue_;
    std::mutex queue_mutex_;
    std::condition_variable queue_cv_;
    
    // CD player components (will be created in thread)
    CDDrive* drive_;
    AudioOutput* output_;
    AudioPlayer* player_;
    
    const char* device_;
    bool verbose_;
    
    // Tray detection
    bool last_tray_open_state_;  // Track if tray was open to detect closing
};

// Global helper function to send key events to CD player
void sendKeyToCDPlayer(char key);

#endif // CDPLAYER_THREAD_H
