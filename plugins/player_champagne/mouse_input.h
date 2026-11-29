#ifndef MOUSE_INPUT_H
#define MOUSE_INPUT_H

#include <string>
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <dirent.h>
#include <cstring>
#include <chrono>
#include "debug.h"
#include "cursor_smoothing.h"
#include "../../src/runtime_log.h"

struct MouseEvent {
    enum Type {
        NONE,
        BUTTON_DOWN,
        BUTTON_MOVE,
        BUTTON_UP
    };
    
    Type type{NONE};
    int x{0};
    int y{0};
};

class MouseInput {
private:
    int fd{-1};
    std::string devicePath;
    int currentX{0};
    int currentY{0};
    bool buttonPressed{false};
    
    // Screen dimensions for boundary checking
    int screenWidth{1024};
    int screenHeight{600};
    
    // Lissage du curseur
    CursorSmoothing cursorSmoothing_;
    
    // Gestion du temps pour deltaTime
    std::chrono::high_resolution_clock::time_point lastUpdateTime_;
    bool isInitialized_{false};
    
    // Optimisation: track dernière position rendue
    int lastRenderedX_{0};
    int lastRenderedY_{0};
    
public:
    MouseInput() = default;
    
    ~MouseInput() {
        close();
    }
    
    // Find and open mouse device
    bool init(const std::string& deviceHint = "") {
        if (!deviceHint.empty()) {
            return openDevice(deviceHint);
        }
        
        // Try to auto-detect mouse device
        DIR* dir = opendir("/dev/input");
        if (!dir) {
            runtime_log::warningf("Cannot open /dev/input");
            return false;
        }
        
        struct dirent* entry;
        while ((entry = readdir(dir)) != nullptr) {
            if (strncmp(entry->d_name, "event", 5) == 0) {
                std::string path = "/dev/input/" + std::string(entry->d_name);
                if (isMouseDevice(path)) {
                    closedir(dir);
                    return openDevice(path);
                }
            }
        }
        
        closedir(dir);
        
        // Fallback: try /dev/input/mice (combined mouse device)
        if (openDevice("/dev/input/mice")) {
            return true;
        }
        
        runtime_log::warningf("No mouse device found");
        return false;
    }
    
    void setScreenDimensions(int width, int height) {
        screenWidth = width;
        screenHeight = height;
        cursorSmoothing_.setScreenDimensions(width, height);
    }
    
    // Check if device is a mouse
    bool isMouseDevice(const std::string& path) {
        int testFd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (testFd < 0) {
            return false;
        }
        
        char name[256] = "Unknown";
        ioctl(testFd, EVIOCGNAME(sizeof(name)), name);
        std::string deviceName(name);
        
        // Convert to lowercase for comparison
        for (char& c : deviceName) {
            c = tolower(c);
        }
        
        ::close(testFd);
        
        // Check if device name contains mouse-related keywords
        return deviceName.find("mouse") != std::string::npos ||
               deviceName.find("pointer") != std::string::npos ||
               deviceName.find("trackball") != std::string::npos;
    }
    
    bool openDevice(const std::string& path) {
        fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            return false;
        }
        
        devicePath = path;
        
        // Initialize position at center
        currentX = screenWidth / 2;
        currentY = screenHeight / 2;
        
        return true;
    }
    
    void close() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    
    MouseEvent pollEvent() {
        MouseEvent event;
        event.type = MouseEvent::NONE;
        
        if (fd < 0) {
            return event;
        }

        // Initialiser le temps au premier poll
        if (!isInitialized_) {
            lastUpdateTime_ = std::chrono::high_resolution_clock::now();
            cursorSmoothing_.reset(currentX, currentY);
            isInitialized_ = true;
        }

        struct input_event ev;
        ssize_t n = read(fd, &ev, sizeof(ev));
        
        if (n != sizeof(ev)) {
            return event;
        }
        
        // Calculer deltaTime depuis le dernier update
        auto now = std::chrono::high_resolution_clock::now();
        float deltaTime = std::chrono::duration<float>(now - lastUpdateTime_).count();
        lastUpdateTime_ = now;
        
        // Limiter deltaTime à 16ms (60 FPS) pour éviter des jumps énormes
        if (deltaTime > 0.016f) {
            deltaTime = 0.016f;
        }

        // Handle mouse events
        if (ev.type == EV_REL) {
            if (ev.code == REL_X) {
                currentX += ev.value;
                // Clamp avant lissage
                if (currentX < 0) currentX = 0;
                if (currentX >= screenWidth) currentX = screenWidth - 1;
                
                // Mettre à jour la position lissée (toujours, pas seulement si bouton pressé)
                cursorSmoothing_.updatePosition(currentX, currentY, deltaTime);
            } else if (ev.code == REL_Y) {
                currentY += ev.value;
                // Clamp avant lissage
                if (currentY < 0) currentY = 0;
                if (currentY >= screenHeight) currentY = screenHeight - 1;
                
                // Mettre à jour la position lissée (toujours, pas seulement si bouton pressé)
                cursorSmoothing_.updatePosition(currentX, currentY, deltaTime);
            }
        } else if (ev.type == EV_KEY) {
            // Handle left mouse button (BTN_LEFT or BTN_MOUSE)
            if (ev.code == BTN_LEFT || ev.code == BTN_MOUSE) {
                if (ev.value == 1) {  // Button pressed
                    buttonPressed = true;
                    int smoothX = cursorSmoothing_.getX();
                    int smoothY = cursorSmoothing_.getY();
                    event.type = MouseEvent::BUTTON_DOWN;
                    event.x = smoothX;
                    event.y = smoothY;
                } else if (ev.value == 0) {  // Button released
                    buttonPressed = false;
                    int smoothX = cursorSmoothing_.getX();
                    int smoothY = cursorSmoothing_.getY();
                    event.type = MouseEvent::BUTTON_UP;
                    event.x = smoothX;
                    event.y = smoothY;
                }
            }
        }
        
        return event;
    }
    
    bool isActive() const {
        return fd >= 0;
    }

    /**
     * Obtient la configuration du lissage du curseur
     */
    CursorSmoothing::Config& getCursorSmoothingConfig() {
        return cursorSmoothing_.getConfig();
    }

    /**
     * Obtient la configuration du lissage du curseur (const)
     */
    const CursorSmoothing::Config& getCursorSmoothingConfig() const {
        return cursorSmoothing_.getConfig();
    }
    
    /**
     * Obtient la position X lissée du curseur
     */
    int getSmoothedX() const {
        return cursorSmoothing_.getX();
    }
    
    /**
     * Obtient la position Y lissée du curseur
     */
    int getSmoothedY() const {
        return cursorSmoothing_.getY();
    }
};

#endif // MOUSE_INPUT_H
