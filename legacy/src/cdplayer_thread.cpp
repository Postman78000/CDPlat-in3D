#include "cdplayer_thread.h"
#include "CDDrive.hpp"
#include "AudioOutput.hpp"
#include "AudioPlayer.hpp"
#include "Debug.hpp"
#include <cstdio>
#include <unistd.h>
#include <chrono>
#include <thread>

// Global CD player instance
extern CDPlayerThread g_cdPlayer;

// Helper function to send key events to CD player
void sendKeyToCDPlayer(char key) {
    if (g_cdPlayer.isRunning()) {
        g_cdPlayer.sendKeyEvent(key);
    }
}

CDPlayerThread::CDPlayerThread()
    : running_(false)
    , initialized_(false)
    , cd_initialized_(false)
    , drive_(nullptr)
    , output_(nullptr)
    , player_(nullptr)
    , device_("/dev/cdrom")
    , verbose_(false)
    , last_tray_open_state_(true)  // Assume tray is open initially
{
}

CDPlayerThread::~CDPlayerThread() {
    stop();
}

bool CDPlayerThread::start() {
    if (running_) {
        return true; // Already running
    }
    
    running_ = true;
    
    int result = pthread_create(&thread_, nullptr, threadFunc, this);
    if (result != 0) {
        ERROR_PRINT("Failed to create CD player thread");
        running_ = false;
        return false;
    }
    
    // Wait a bit for thread initialization
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    return true;
}

void CDPlayerThread::stop() {
    if (!running_) {
        return;
    }
    
    running_ = false;
    
    // Wake up the thread if it's waiting
    {
        std::lock_guard<std::mutex> lock(queue_mutex_);
        queue_cv_.notify_one();
    }
    
    pthread_join(thread_, nullptr);
    
    // Cleanup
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
    initialized_ = false;
}

void CDPlayerThread::sendKeyEvent(char key) {
    if (!running_) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(queue_mutex_);
    command_queue_.push(key);
    queue_cv_.notify_one();
}

void* CDPlayerThread::threadFunc(void* arg) {
    CDPlayerThread* self = static_cast<CDPlayerThread*>(arg);
    self->run();
    return nullptr;
}

void CDPlayerThread::run() {
    // Initialize CD drive
    drive_ = new CDDrive();
    
    // Initialize audio output
    output_ = new AudioOutput();
    if (!output_->initialize()) {
        ERROR_PRINT("Warning: ALSA initialization failed, audio will be sent to stdout\n");
    }
    
    // Create audio player
    player_ = new AudioPlayer(*drive_, *output_);
    player_->setVerbose(verbose_);
    
    initialized_ = true;
    
    // Main command loop
    while (running_) {
        char cmd = '\0';
        
        // Wait for command with timeout
        {
            std::unique_lock<std::mutex> lock(queue_mutex_);
            
            // Wait for command or timeout (1 second)
            if (queue_cv_.wait_for(lock, std::chrono::seconds(1),
                [this] { return !command_queue_.empty() || !running_; })) {
                
                if (!running_) {
                    break;
                }
                
                if (!command_queue_.empty()) {
                    cmd = command_queue_.front();
                    command_queue_.pop();
                }
            }
        }
        
        if (cmd != '\0') {
            processCommand(cmd);
        }
        
        // Check if CD tray was just closed (and we don't have CD initialized)
        if (!cd_initialized_ && drive_) {
            // Check if a CD is present in the drive
            bool has_media = drive_->hasMedia(device_);
            
            if (has_media && !last_tray_open_state_) {
                // CD was just inserted - auto-initialize it
                processCommand('d');  // Automatically initialize CD
            }
            
            last_tray_open_state_ = has_media;  // Update state
        }
    }
    
    // Cleanup before exit
    if (cd_initialized_) {
        player_->stop();
        drive_->close();
    }
}

void CDPlayerThread::processCommand(char cmd) {
    // Ignore newline and carriage return
    if (cmd == '\n' || cmd == '\r') {
        return;
    }
    
    switch (cmd) {
        case 'd':
            if (cd_initialized_) {
            } else {
                if (drive_->open(device_)) {
                    cd_initialized_ = true;
                } else {
                }
            }
            break;
            
        case 'e':
            if (cd_initialized_) {
                player_->stop();
            }
            drive_->eject();
            if (cd_initialized_) {
                drive_->close();
                cd_initialized_ = false;
            }
            break;
            
        case 'p':
            if (!cd_initialized_) {
            } else if (!player_->isPlaying() && !player_->isPaused()) {
                // Start playing current track
                player_->play(player_->getCurrentTrack());
            } else if (player_->isPlaying() && !player_->isPaused()) {
                // Pause
                player_->pause();
            } else if (player_->isPaused() && !player_->isPlaying()) {
                // Resume
                player_->resume();
            }
            break;
            
        case 's':
            if (!cd_initialized_) {
            } else {
                player_->stop();
            }
            break;
            
        case 'n':
            if (!cd_initialized_) {
            } else {
                player_->nextTrack();
            }
            break;
            
        case 'b':
            if (!cd_initialized_) {
            } else {
                player_->previousTrack();
            }
            break;
            
        case '?':
            break;
            
        default:
            break;
    }
}
