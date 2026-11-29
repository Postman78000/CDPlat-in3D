#pragma once

#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <array>
#include <functional>
#include <chrono>
#include <linux/uinput.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include "debug.h"
#include "matrix_display.h"

// Forward declaration for CD player function
void sendKeyToCDPlayer(char key);

// Keyboard event sender using uinput
class KeyboardEventSender {
public:
    static KeyboardEventSender& getInstance() {
        static KeyboardEventSender instance;
        return instance;
    }
    
    void sendKey(char key) {
        // Send to CD player thread if it's running
        sendKeyToCDPlayer(key);
        
        if (uinput_fd_ < 0) {
            DEBUG_LOG(std::string("Keyboard event (simulated): '") + key + "'");
            return;
        }
        
        // Get the key code for the character
        int keycode = charToKeycode(key);
        if (keycode < 0) {
            DEBUG_ERROR(std::string("Unknown key: ") + key);
            return;
        }
        
        // Send key press
        sendKeyEvent(keycode, 1);
        // Send key release
        sendKeyEvent(keycode, 0);
    }

private:
    int uinput_fd_;
    
    KeyboardEventSender() {
        // Try to open uinput device
        uinput_fd_ = open("/dev/uinput", O_WRONLY | O_NONBLOCK);
        if (uinput_fd_ < 0) {
            DEBUG_WARNING("Could not open /dev/uinput. Keyboard events will be simulated only.");
            return;
        }
        
        // Setup device
        struct uinput_setup usetup;
        std::memset(&usetup, 0, sizeof(usetup));
        usetup.id.bustype = BUS_USB;
        usetup.id.vendor = 0x1234;
        usetup.id.product = 0x5678;
        std::strcpy(usetup.name, "LCD Keyboard");
        
        // Enable key events
        ioctl(uinput_fd_, UI_SET_EVBIT, EV_KEY);
        
        // Enable all keys we might use
        for (int i = KEY_A; i <= KEY_Z; i++) {
            ioctl(uinput_fd_, UI_SET_KEYBIT, i);
        }
        ioctl(uinput_fd_, UI_SET_KEYBIT, KEY_Q);
        ioctl(uinput_fd_, UI_SET_KEYBIT, KEY_D);
        
        if (ioctl(uinput_fd_, UI_DEV_CREATE, &usetup) < 0) {
            DEBUG_WARNING("Could not create uinput device");
            close(uinput_fd_);
            uinput_fd_ = -1;
        }
    }
    
    ~KeyboardEventSender() {
        if (uinput_fd_ >= 0) {
            ioctl(uinput_fd_, UI_DEV_DESTROY);
            close(uinput_fd_);
        }
    }
    
    int charToKeycode(char key) {
        switch (key) {
            case 'p': return KEY_P;
            case 'b': return KEY_B;
            case 'n': return KEY_N;
            case 's': return KEY_S;
            case 'e': return KEY_E;
            case 'q': return KEY_Q;
            case 'd': return KEY_D;
            default: return -1;
        }
    }
    
    void sendKeyEvent(int keycode, int value) {
        if (uinput_fd_ < 0) return;
        
        struct input_event ev;
        std::memset(&ev, 0, sizeof(ev));
        ev.type = EV_KEY;
        ev.code = keycode;
        ev.value = value;
        
        if (write(uinput_fd_, &ev, sizeof(ev)) < 0) {
            DEBUG_WARNING("Could not send key event");
        }
        
        // Send sync event
        std::memset(&ev, 0, sizeof(ev));
        ev.type = EV_SYN;
        ev.code = SYN_REPORT;
        write(uinput_fd_, &ev, sizeof(ev));
    }
};


// Base Widget class - common properties and methods
class Widget {
public:
    struct Rect {
        int x, y, w, h;
    };

    Widget(const std::string& name, const Rect& bounds)
        : name_(name), bounds_(bounds), visible_(true), enabled_(true) {}
    
    virtual ~Widget() = default;

    // Pure virtual methods - must be implemented by derived classes
    virtual void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) = 0;
    virtual bool handleTouch(int x, int y) = 0;
    
    // Common methods
    virtual bool contains(int x, int y) const {
        return x >= bounds_.x && x < (bounds_.x + bounds_.w) &&
               y >= bounds_.y && y < (bounds_.y + bounds_.h);
    }
    
    virtual void setVisible(bool visible) { visible_ = visible; }
    virtual void setEnabled(bool enabled) { enabled_ = enabled; }
    
    bool isVisible() const { return visible_; }
    bool isEnabled() const { return enabled_; }
    const std::string& getName() const { return name_; }
    const Rect& getBounds() const { return bounds_; }

protected:
    std::string name_;
    Rect bounds_;
    bool visible_;
    bool enabled_;
};

// ============================================================================
// Display Widgets - Base class for LCD display panels
// ============================================================================

// Base class for all LCD display widgets
class DisplayWidget : public Widget {
public:
    DisplayWidget(const std::string& name, const Rect& bounds, const Image& panelImage)
        : Widget(name, bounds), panelImage_(panelImage) {}
    
    virtual ~DisplayWidget() = default;

    // Render the panel background
    virtual void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override;
    
    // Display widgets don't respond to touch
    bool handleTouch(int /*x*/, int /*y*/) override {
        return false;
    }
    
    // Set the background panel image
    void setPanelImage(const Image& image) { panelImage_ = image; }
    const Image& getPanelImage() const { return panelImage_; }
    
    // Helper for alpha blending - used by derived classes and rendering
    static void alphaBlit(const Image& src, const Rect& dstRect, 
                          std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight);

protected:
    Image panelImage_;
};


// ============================================================================
// Matrix Text Display - LCD afficheur matriciel texte
// ============================================================================

class MatrixTextDisplay : public DisplayWidget {
public:
    MatrixTextDisplay(const std::string& name, const Rect& bounds, const Image& panelImage)
        : DisplayWidget(name, bounds, panelImage),
          topText_(""), bottomText_(""), scrollTick_(0), staticTick_(0),
          msg1_x_(bounds.x), msg1_y_(bounds.y),
          msg2_x_(bounds.x), msg2_y_(bounds.y + bounds.h / 2) {}
    
    virtual ~MatrixTextDisplay() = default;

    // Render with animated text
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override;
    
    // Public properties for text content
    void setTopText(const std::string& text) { topText_ = text; }
    void setBottomText(const std::string& text) { bottomText_ = text; }
    
    const std::string& getTopText() const { return topText_; }
    const std::string& getBottomText() const { return bottomText_; }
    
    // Message position control
    void setMessagePositions(int msg1_x, int msg1_y, int msg2_x, int msg2_y) {
        msg1_x_ = msg1_x;
        msg1_y_ = msg1_y;
        msg2_x_ = msg2_x;
        msg2_y_ = msg2_y;
    }
    
    // Animation control
    void updateAnimation(int deltaScroll) { 
        scrollTick_ += deltaScroll; 
    }
    void resetAnimation() { 
        scrollTick_ = 0;
        staticTick_ = 0;
    }
    
    // Configuration
    void setMatrixConfig(const MatrixConfig& cfg) { matrixConfig_ = cfg; }
    const MatrixConfig& getMatrixConfig() const { return matrixConfig_; }
    
    void setDrawSeparators(bool draw) {
        matrixConfig_.drawSeparators = draw;
    }
    
    // Animation state (for synchronization)
    int getScrollTick() const { return scrollTick_; }

private:
    std::string topText_;
    std::string bottomText_;
    int scrollTick_;
    int staticTick_;
    MatrixConfig matrixConfig_;
    int msg1_x_;
    int msg1_y_;
    int msg2_x_;
    int msg2_y_;
    friend class LCDInterfacePlugin;  // Allow plugin to access private members for message rendering
};

// ============================================================================
// Equalizer Display - LCD afficheur des barres de niveau sonore
// ============================================================================

// Audio stream interface for equalizer (optional)
struct AudioStream {
    virtual ~AudioStream() = default;
    
    // Get audio levels for all columns
    virtual std::vector<int> getLevels() = 0;
};

class EqualizerDisplay : public DisplayWidget {
public:
    EqualizerDisplay(const std::string& name, const Rect& bounds, const Image& panelImage)
        : DisplayWidget(name, bounds, panelImage),
                    audioStream_(nullptr), columns_(14), rectangles_(12), updateCounter_(0) {
                eqLevels_.assign(columns_, 0);
    }
    
    virtual ~EqualizerDisplay() = default;

    // Render with equalizer bars
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override;
    
    // Audio stream configuration (optional)
    void setAudioStream(std::shared_ptr<AudioStream> stream) {
        audioStream_ = stream;
    }
    
    std::shared_ptr<AudioStream> getAudioStream() const {
        return audioStream_;
    }
    
    // Direct level access (for random animation or audio-less mode)
    void setLevels(const std::vector<int>& levels) {
        eqLevels_ = levels;
    }
    
    const std::vector<int>& getLevels() const {
        return eqLevels_;
    }

    void setEqualizerConfig(int columns, int rectangles) {
        columns_ = std::max(1, columns);
        rectangles_ = std::max(1, rectangles);
        eqLevels_.assign(static_cast<size_t>(columns_), 0);
    }

    int getColumns() const { return columns_; }
    int getRectangles() const { return rectangles_; }
    
    // Update control (throttled updates)
    void updateLevels() {
        if (audioStream_) {
            eqLevels_ = audioStream_->getLevels();
            if (static_cast<int>(eqLevels_.size()) != columns_) {
                eqLevels_.resize(static_cast<size_t>(columns_), 0);
            }
        }
    }
    
    void setUpdateCounter(int counter) { updateCounter_ = counter; }
    int getUpdateCounter() const { return updateCounter_; }

private:
    std::shared_ptr<AudioStream> audioStream_;
    std::vector<int> eqLevels_;
    int columns_;
    int rectangles_;
    int updateCounter_;
};

// ============================================================================
// Interactive Button Widgets
// ============================================================================


// Button widget - toggle button with ON/OFF states
class Button : public Widget {
public:
    Button(const std::string& name, const Rect& bounds, 
           const Image& imageOn, const Image& imageOff)
        : Widget(name, bounds), imageOn_(imageOn), imageOff_(imageOff), isOn_(false) {}
    
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) return;
        
        const Image& currentImage = isOn_ ? imageOn_ : imageOff_;
        alphaBlit(currentImage, bounds_, framebuffer, fbWidth, fbHeight);
    }
    
    bool handleTouch(int x, int y) override {
        if (!enabled_ || !visible_) return false;
        
        if (contains(x, y)) {
            toggle();
            return true;
        }
        return false;
    }
    
    virtual void toggle() {
        isOn_ = !isOn_;
    }
    
    void setState(bool on) { isOn_ = on; }
    bool getState() const { return isOn_; }

protected:
    Image imageOn_;
    Image imageOff_;
    bool isOn_;
    
    // Alpha blending helper
    void alphaBlit(const Image& src, const Rect& dstRect, 
                   std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
        const int stride = fbWidth * 4;
        for (int y = 0; y < src.h; ++y) {
            int dy = dstRect.y + y;
            if (dy < 0 || dy >= fbHeight) continue;
            
            for (int x = 0; x < src.w; ++x) {
                int dx = dstRect.x + x;
                if (dx < 0 || dx >= fbWidth) continue;
                
                size_t dstIndex = static_cast<size_t>(dy) * stride + dx * 4;
                size_t srcIndex = static_cast<size_t>(y) * src.w * 4 + x * 4;
                
                unsigned char sa = src.bgra[srcIndex + 3];
                if (sa == 0) continue;
                
                if (sa == 255) {
                    // Fast path: fully opaque
                    framebuffer[dstIndex + 0] = src.bgra[srcIndex + 0];
                    framebuffer[dstIndex + 1] = src.bgra[srcIndex + 1];
                    framebuffer[dstIndex + 2] = src.bgra[srcIndex + 2];
                    framebuffer[dstIndex + 3] = 255;
                } else {
                    // Alpha blending
                    unsigned char sb = src.bgra[srcIndex + 0];
                    unsigned char sg = src.bgra[srcIndex + 1];
                    unsigned char sr = src.bgra[srcIndex + 2];
                    
                    unsigned char db = framebuffer[dstIndex + 0];
                    unsigned char dg = framebuffer[dstIndex + 1];
                    unsigned char dr = framebuffer[dstIndex + 2];
                    
                    unsigned char invA = static_cast<unsigned char>(255 - sa);
                    framebuffer[dstIndex + 0] = static_cast<unsigned char>((sb * sa + db * invA) / 255);
                    framebuffer[dstIndex + 1] = static_cast<unsigned char>((sg * sa + dg * invA) / 255);
                    framebuffer[dstIndex + 2] = static_cast<unsigned char>((sr * sa + dr * invA) / 255);
                    framebuffer[dstIndex + 3] = 255;
                }
            }
        }
    }
};


// PowerButton - specialized button with callback on state change
class PowerButton : public Button {
public:
    using StateChangeCallback = std::function<void(bool isOn)>;
    
    PowerButton(const std::string& name, const Rect& bounds,
                const Image& imageOn, const Image& imageOff,
                StateChangeCallback callback = nullptr)
        : Button(name, bounds, imageOn, imageOff), onStateChange_(callback) {}
    
    void toggle() override {
        isOn_ = !isOn_;
        if (onStateChange_) {
            onStateChange_(isOn_);
        }
    }
    
    void setStateChangeCallback(StateChangeCallback callback) {
        onStateChange_ = callback;
    }

private:
    StateChangeCallback onStateChange_;
};
// InteractiveButton - Button that sends keyboard events on toggle
class InteractiveButton : public Button {
public:
    using StateChangeCallback = std::function<void(bool isOn)>;
    
    InteractiveButton(const std::string& name, const Rect& bounds,
                      const Image& imageOn, const Image& imageOff,
                      char keyEvent = '\0', bool isPowerButton = false,
                      StateChangeCallback callback = nullptr,
                      bool isMomentary = false)
        : Button(name, bounds, imageOn, imageOff), keyEvent_(keyEvent),
          isPowerButton_(isPowerButton), onStateChange_(callback),
          isMomentary_(isMomentary), autoOffTime_() {}
    
    void toggle() override {
        // For momentary buttons: always go ON and send event, will auto-OFF later
        if (isMomentary_) {
            isOn_ = true;
            if (keyEvent_ != '\0') {
                KeyboardEventSender::getInstance().sendKey(keyEvent_);
            }
            // Schedule auto-off after 1 second (1000ms)
            autoOffTime_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
            return;
        }
        
        // For toggle buttons (play, power): normal behavior
        isOn_ = !isOn_;
        
        // Send keyboard event (but not for power button, it's handled by callback)
        if (!isPowerButton_ && keyEvent_ != '\0') {
            KeyboardEventSender::getInstance().sendKey(keyEvent_);
        }
        
        // Call state change callback if set
        if (isPowerButton_ && onStateChange_) {
            onStateChange_(isOn_);
        }
    }
    
    // Check if button should auto-off and do it (called from main loop)
    bool updateAutoOff() {
        if (isMomentary_ && isOn_ && autoOffTime_.time_since_epoch().count() > 0) {
            if (std::chrono::steady_clock::now() >= autoOffTime_) {
                isOn_ = false;  // Turn off WITHOUT sending keyboard event
                autoOffTime_ = std::chrono::steady_clock::time_point();  // Reset timer
                return true;  // Needs redraw
            }
        }
        return false;
    }
    
    void setKeyEvent(char key) { keyEvent_ = key; }
    void setStateChangeCallback(StateChangeCallback callback) {
        onStateChange_ = callback;
    }
    bool isMomentary() const { return isMomentary_; }

private:
    char keyEvent_;
    bool isPowerButton_;
    StateChangeCallback onStateChange_;
    bool isMomentary_;
    std::chrono::steady_clock::time_point autoOffTime_;
};