#ifndef TOUCHSCREEN_USB_H
#define TOUCHSCREEN_USB_H

#include <string>
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <dirent.h>
#include <cstring>
#include <errno.h>
#include "debug.h"
#include "../../src/runtime_log.h"

struct TouchEvent {
    enum Type {
        NONE,
        TOUCH_DOWN,
        TOUCH_MOVE,
        TOUCH_UP
    };
    
    Type type{NONE};
    int x{0};
    int y{0};
};

class TouchscreenUSB {
private:
    int fd{-1};
    std::string devicePath;
    int currentX{0};
    int currentY{0};
    bool touching{false};
    bool touchDownPending{false};
    
    // Resolution mapping
    int screenWidth{1024};
    int screenHeight{600};
    int absMinX{0};
    int absMinY{0};
    int absMaxX{4095};  // Default, will be updated from device
    int absMaxY{4095};  // Default, will be updated from device
    
public:
    TouchscreenUSB() = default;
    
    ~TouchscreenUSB() {
        close();
    }
    
    // Find and open touchscreen device
    bool init(const std::string& deviceHint = "") {
        if (!deviceHint.empty()) {
            DEBUG_INFO("Attempting to open touchscreen device: " << deviceHint);
            if (openDevice(deviceHint)) {
                DEBUG_INFO("Successfully opened touchscreen device: " << deviceHint);
                return true;
            } else {
                DEBUG_INFO("Failed to open provided device: " << deviceHint);
                return false;
            }
        }
        
        // Try to auto-detect touchscreen device
        DIR* dir = opendir("/dev/input");
        if (!dir) {
            runtime_log::warningf("Cannot open /dev/input");
            DEBUG_INFO("ERROR: Cannot open /dev/input directory - check permissions");
            return false;
        }
        
        struct dirent* entry;
        int devicesChecked = 0;
        while ((entry = readdir(dir)) != nullptr) {
            if (strncmp(entry->d_name, "event", 5) == 0) {
                std::string path = "/dev/input/" + std::string(entry->d_name);
                devicesChecked++;
                DEBUG_INFO("Checking device: " << path);
                if (isTouchscreenDevice(path)) {
                    closedir(dir);
                    DEBUG_INFO("Found touchscreen device: " << path);
                    return openDevice(path);
                }
            }
        }
        
        closedir(dir);
        DEBUG_INFO("Auto-detection: Checked " << devicesChecked << " devices, none matched touchscreen criteria");
        
        // Fallback: try common event devices
        DEBUG_INFO("Trying fallback approach for common event devices...");
        for (int i = 0; i < 10; ++i) {
            std::string path = "/dev/input/event" + std::to_string(i);
            DEBUG_INFO("Fallback: Trying " << path);
            if (isTouchscreenDevice(path)) {
                DEBUG_INFO("Fallback: Found touchscreen at " << path);
                return openDevice(path);
            }
        }
        
        runtime_log::warningf("No touchscreen device found");
        DEBUG_INFO("ERROR: No touchscreen device found - reverting to mouse input");
        return false;
    }
    
    void close() {
        if (fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    
    // Set screen dimensions for coordinate mapping
    void setScreenDimensions(int width, int height) {
        screenWidth = width;
        screenHeight = height;
    }
    
    // Poll for touch events (non-blocking)
    TouchEvent pollEvent() {
        if (fd < 0) {
            return TouchEvent{TouchEvent::NONE, 0, 0};
        }
        
        struct input_event ev;
        ssize_t n = read(fd, &ev, sizeof(ev));
        
        if (n != sizeof(ev)) {
            return TouchEvent{TouchEvent::NONE, 0, 0};
        }
        
        // Process input event
        if (ev.type == EV_ABS) {
            if (ev.code == ABS_X || ev.code == ABS_MT_POSITION_X) {
                currentX = normalizeCoordinate(ev.value, absMinX, absMaxX, screenWidth);
            } else if (ev.code == ABS_Y || ev.code == ABS_MT_POSITION_Y) {
                currentY = normalizeCoordinate(ev.value, absMinY, absMaxY, screenHeight);
            }
        } else if (ev.type == EV_KEY) {
            if (ev.code == BTN_TOUCH || ev.code == BTN_LEFT) {
                if (ev.value == 1 && !touching) {
                    touching = true;
                    touchDownPending = true;
                } else if (ev.value == 0 && touching) {
                    touching = false;
                    touchDownPending = false;
                    return TouchEvent{TouchEvent::TOUCH_UP, currentX, currentY};
                }
            }
        } else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
            if (touching && touchDownPending) {
                touchDownPending = false;
                return TouchEvent{TouchEvent::TOUCH_DOWN, currentX, currentY};
            }
            if (touching) {
                return TouchEvent{TouchEvent::TOUCH_MOVE, currentX, currentY};
            }
        }
        
        return TouchEvent{TouchEvent::NONE, 0, 0};
    }
    
    bool isOpen() const {
        return fd >= 0;
    }
    
    std::string getDevicePath() const {
        return devicePath;
    }
    
private:
    bool openDevice(const std::string& path) {
        fd = ::open(path.c_str(), O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            DEBUG_INFO("Failed to open " << path << " - errno: " << errno);
            if (errno == EACCES) {
                DEBUG_INFO("Permission denied - try: sudo chmod 666 " << path);
            } else if (errno == ENOENT) {
                DEBUG_INFO("Device does not exist");
            }
            return false;
        }
        
        devicePath = path;
        
        // Query device capabilities and max values
        struct input_absinfo absinfo;
        if (ioctl(fd, EVIOCGABS(ABS_X), &absinfo) == 0) {
            absMinX = absinfo.minimum;
            absMaxX = absinfo.maximum;
        } else if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &absinfo) == 0) {
            absMinX = absinfo.minimum;
            absMaxX = absinfo.maximum;
        }
        
        if (ioctl(fd, EVIOCGABS(ABS_Y), &absinfo) == 0) {
            absMinY = absinfo.minimum;
            absMaxY = absinfo.maximum;
        } else if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &absinfo) == 0) {
            absMinY = absinfo.minimum;
            absMaxY = absinfo.maximum;
        }
        
        // Get device name
        char name[256] = "Unknown";
        ioctl(fd, EVIOCGNAME(sizeof(name)), name);
        
        DEBUG_INFO("Opened touchscreen device: " << path);
        DEBUG_INFO("  Name: " << name);
        DEBUG_INFO("  Resolution: " << absMaxX << "x" << absMaxY << " -> " 
                  << screenWidth << "x" << screenHeight);
        
        return true;
    }
    
    #define NBITS(x) ((((x)-1)/(sizeof(long) * 8))+1)
    
    static inline bool test_bit(int bit, const unsigned long* array) {
        return (array[bit / (sizeof(long) * 8)] & (1UL << (bit % (sizeof(long) * 8)))) != 0;
    }

    static int normalizeCoordinate(int value, int absMin, int absMax, int screenSize) {
        if (screenSize <= 1) {
            return 0;
        }

        int range = absMax - absMin;
        if (range <= 0) {
            range = 1;
        }

        int adjusted = value - absMin;
        if (adjusted < 0) {
            adjusted = 0;
        } else if (adjusted > range) {
            adjusted = range;
        }

        const int maxPixel = screenSize - 1;
        const long long mapped = static_cast<long long>(adjusted) * maxPixel / range;
        if (mapped < 0) {
            return 0;
        }
        if (mapped > maxPixel) {
            return maxPixel;
        }
        return static_cast<int>(mapped);
    }
    
    bool isTouchscreenDevice(const std::string& path) {
        int testFd = ::open(path.c_str(), O_RDONLY);
        if (testFd < 0) {
            DEBUG_INFO("Cannot open " << path << " for detection (errno: " << errno << ")");
            return false;
        }
        
        // Check if device supports absolute positioning
        unsigned long evbit = 0;
        ioctl(testFd, EVIOCGBIT(0, sizeof(evbit)), &evbit);
        
        bool hasAbs = (evbit & (1 << EV_ABS)) != 0;
        bool hasKey = (evbit & (1 << EV_KEY)) != 0;
        
        if (hasAbs && hasKey) {
            // Check for touch-specific capabilities
            unsigned long absbit[NBITS(ABS_MAX)] = {0};
            ioctl(testFd, EVIOCGBIT(EV_ABS, sizeof(absbit)), absbit);
            
            bool hasX = test_bit(ABS_X, absbit) || test_bit(ABS_MT_POSITION_X, absbit);
            bool hasY = test_bit(ABS_Y, absbit) || test_bit(ABS_MT_POSITION_Y, absbit);
            
            ::close(testFd);
            return hasX && hasY;
        }
        
        ::close(testFd);
        return false;
    }
};

#endif // TOUCHSCREEN_USB_H

