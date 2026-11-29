#pragma once

#include <string>
#include <vector>
#include <memory>
#include <optional>
#include <array>
#include <functional>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <linux/uinput.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <iostream>
#include "debug.h"
#include "matrix_display.h"
#include "simple_text_renderer.h"

// Keyboard event sender using uinput
class KeyboardEventSender {
public:
    static KeyboardEventSender& getInstance() {
        static KeyboardEventSender instance;
        return instance;
    }
    
    void sendKey(char key) {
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
            case 't': return KEY_T;
            case 'i': return KEY_I;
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
        : name_(name), bounds_(bounds), visible_(true), enabled_(true), layer_(1) {}
    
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
    virtual void setLayer(int layer) { layer_ = layer; }
    
    bool isVisible() const { return visible_; }
    bool isEnabled() const { return enabled_; }
    int getLayer() const { return layer_; }
    const std::string& getName() const { return name_; }
    const Rect& getBounds() const { return bounds_; }

protected:
    std::string name_;
    Rect bounds_;
    bool visible_;
    bool enabled_;
    int layer_;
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

// Forward declaration
void drawEqualizerBars(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                       const std::vector<int>& levels, int columns, int rectangles,
                       int startX, int startY, int areaW, int areaH);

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

    // Equalizer display parameters from JSON
    void setEqualizerDisplay(int x, int y, int width, int height) {
        eq_x_ = x;
        eq_y_ = y;
        eq_width_ = width;
        eq_height_ = height;
    }
    
    int getEqualizerX() const { return eq_x_; }
    int getEqualizerY() const { return eq_y_; }
    int getEqualizerWidth() const { return eq_width_; }
    int getEqualizerHeight() const { return eq_height_; }

private:
    int eq_x_{0};
    int eq_y_{0};
    int eq_width_{0};
    int eq_height_{0};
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

// ============================================================================
// ButtonWithBase - Button avec une image de base et icône à 75%
// ============================================================================

class ButtonWithBase : public Button {
public:
    ButtonWithBase(const std::string& name, const Rect& bounds,
                   const Image& baseImage, const Image& imageOn, const Image& imageOff)
        : Button(name, bounds, imageOn, imageOff), baseImage_(baseImage), iconScale_(0.5f) {}
    
    void setIconScale(float scale) { iconScale_ = scale; }
    
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) return;
        
        // 1. Afficher l'image de base (bouton.png) à la taille complète
        alphaBlit(baseImage_, bounds_, framebuffer, fbWidth, fbHeight);
        
        // 2. Afficher l'icône (image_on ou image_off) à la taille configurée, centrée
        const Image& iconImage = isOn_ ? imageOn_ : imageOff_;

        int iconWidth = bounds_.w;
        int iconHeight = bounds_.h;
        if (iconImage.w > 0 && iconImage.h > 0 && bounds_.w > 0 && bounds_.h > 0) {
            float requestedScale = std::max(0.0f, iconScale_);
            float maxWidth = static_cast<float>(bounds_.w) * requestedScale;
            float maxHeight = static_cast<float>(bounds_.h) * requestedScale;

            float scaleX = maxWidth / static_cast<float>(iconImage.w);
            float scaleY = maxHeight / static_cast<float>(iconImage.h);
            float uniformScale = std::min(scaleX, scaleY);
            uniformScale = std::max(0.0f, uniformScale);

            iconWidth = std::max(1, static_cast<int>(std::round(iconImage.w * uniformScale)));
            iconHeight = std::max(1, static_cast<int>(std::round(iconImage.h * uniformScale)));
        }
        
        // Calculer les coordonnées pour centrer l'icône
        int iconX = bounds_.x + (bounds_.w - iconWidth) / 2;
        int iconY = bounds_.y + (bounds_.h - iconHeight) / 2;
        
        Rect iconRect = {iconX, iconY, iconWidth, iconHeight};
        
        // Afficher l'icône redimensionnée avec transparence
        alphaBlitScaled(iconImage, iconRect, framebuffer, fbWidth, fbHeight);
    }

private:
    Image baseImage_;
    float iconScale_{0.5f};
    
    // Alpha blending avec redimensionnement
    void alphaBlitScaled(const Image& src, const Rect& dstRect,
                        std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
        const int stride = fbWidth * 4;
        
        for (int dy = 0; dy < dstRect.h; ++dy) {
            int fbY = dstRect.y + dy;
            if (fbY < 0 || fbY >= fbHeight) continue;
            
            // Calculer la coordonnée Y source (interpolation simple)
            int sy = (dy * src.h) / dstRect.h;
            if (sy >= src.h) sy = src.h - 1;
            
            for (int dx = 0; dx < dstRect.w; ++dx) {
                int fbX = dstRect.x + dx;
                if (fbX < 0 || fbX >= fbWidth) continue;
                
                // Calculer la coordonnée X source
                int sx = (dx * src.w) / dstRect.w;
                if (sx >= src.w) sx = src.w - 1;
                
                size_t dstIndex = static_cast<size_t>(fbY) * stride + fbX * 4;
                size_t srcIndex = static_cast<size_t>(sy) * src.w * 4 + sx * 4;
                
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

// ============================================================================
// Bluetooth Popup Window - Affiche la liste des appareils Bluetooth
// ============================================================================

class BluetoothPopupWindow : public Widget {
public:
    struct BluetoothDeviceItem {
        std::string name;
        std::string address;
        bool paired;
        bool connected;
    };

    struct MessageLine {
        int x{0};
        int y{0};
    };
    
    using DeviceSelectCallback = std::function<void(int deviceIndex)>;
    using AutoRemoteControlPairCallback = std::function<void(const std::string& address, const std::string& name)>;
    
    BluetoothPopupWindow(const std::string& name, const Rect& bounds)
        : Widget(name, bounds), devices_(), selectedIndex_(-1),
          scrollOffset_(0), onDeviceSelect_(nullptr), onAutoRemoteControlPair_(nullptr), hasBackground_(false),
          scrollRemainder_(0), lastTouchX_(0), lastTouchY_(0), isDragging_(false),
          closePending_(false), closeDeadline_(), waitingForList_(false),
                    loadingTick_(0), listShownAt_() {
        visible_ = false;
        waitingForList_ = false;
    }
    
    virtual ~BluetoothPopupWindow() = default;
    
    void showDeviceList(const std::vector<BluetoothDeviceItem>& devices) {
        devices_ = devices;
        // Add "Annuler" option at the end
        BluetoothDeviceItem cancel;
        cancel.name = "Annuler";
        cancel.address = "";
        cancel.paired = false;
        cancel.connected = false;
        devices_.push_back(cancel);
        
        selectedIndex_ = devices_.empty() ? -1 : 0;
        scrollOffset_ = 0;
        scrollRemainder_ = 0;
        isDragging_ = false;
        closePending_ = false;
        waitingForList_ = false; // Clear waiting state when showing the list
        waitingSince_ = std::chrono::steady_clock::time_point{};
        applyPreferredSelection();
        updateScrollOffset();
        visible_ = true;
        listShownAt_ = std::chrono::steady_clock::now();
    }
    
    void hide() {
        visible_ = false;
        devices_.clear();
        selectedIndex_ = -1;
        scrollRemainder_ = 0;
        isDragging_ = false;
        closePending_ = false;
        waitingForList_ = false;
        waitingSince_ = std::chrono::steady_clock::time_point{};
    }

    void showLoading() {
        devices_.clear();
        selectedIndex_ = -1;
        scrollOffset_ = 0;
        scrollRemainder_ = 0;
        isDragging_ = false;
        closePending_ = false;
        waitingForList_ = true;
        loadingTick_ = 0;
        waitingSince_ = std::chrono::steady_clock::now();
        visible_ = true;
    }
    
    bool handleTouch(int x, int y) override {
        if (!visible_ || !enabled_) return false;
        
        // Check if touch is within popup bounds
        if (x < bounds_.x || x >= bounds_.x + bounds_.w ||
            y < bounds_.y || y >= bounds_.y + bounds_.h) {
            return false;
        }
        
        lastTouchX_ = x;
        lastTouchY_ = y;
        isDragging_ = false;
        return true;  // Consume touch-down for drag/selection handling
    }

    bool handleTouchMove(int x, int y) {
        if (!visible_ || !enabled_) return false;
        if (!contains(x, y)) return false;

        const Layout layout = computeLayout();
        if (layout.lineHeight <= 0) return false;

        int deltaY = y - lastTouchY_;
        if (deltaY == 0) return false;

        scrollRemainder_ += deltaY;
        int steps = scrollRemainder_ / layout.lineHeight;
        if (steps != 0) {
            scrollBy(-steps);
            scrollRemainder_ -= steps * layout.lineHeight;
            isDragging_ = true;
            lastTouchY_ = y;
            return true;
        }

        lastTouchY_ = y;
        return false;
    }

    bool handleTouchUp(int x, int y) {
        if (!visible_ || !enabled_) return false;
        if (!contains(x, y)) return false;

        // Guard against spurious touch-up events right after popup appears
        // (can happen when previous press/release bleeds into modal opening).
        if (listShownAt_.time_since_epoch().count() != 0) {
            const auto elapsed = std::chrono::steady_clock::now() - listShownAt_;
            if (elapsed < std::chrono::milliseconds(250)) {
                return true;
            }
        }

        const Layout layout = computeLayout();
        if (layout.visibleLines <= 0 || selectedIndex_ < 0) return true;

        if (!isDragging_) {
            for (int line = 0; line < layout.visibleLines; ++line) {
                const Rect lineRect = getLineRect(layout, line);
                const bool isInLine = (y >= lineRect.y && y < lineRect.y + lineRect.h &&
                                       x >= lineRect.x && x < lineRect.x + lineRect.w);
                if (!isInLine) {
                    continue;
                }

                const int tappedIndex = scrollOffset_ + line;
                if (tappedIndex < 0 || tappedIndex >= static_cast<int>(devices_.size())) {
                    return true;
                }

                selectedIndex_ = tappedIndex;
                centeredFirst_ = false;
                updateScrollOffset();

                if (onDeviceSelect_) {
                    onDeviceSelect_(selectedIndex_);
                }
                // NOTE: Don't schedule close here - let handleBluetoothDeviceSelection() handle timing
                // This avoids imposing 3s delay on "Annuler" selection
                return true;
            }
        }

        return true;
    }

    bool handleWheel(int x, int y, int deltaLines) {
        if (!visible_ || !enabled_) return false;
        if (!contains(x, y)) return false;
        if (deltaLines == 0) return false;

        scrollBy(deltaLines);
        return true;
    }
    
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) return;
        
        // Draw popup window background image FIRST (before darkening overlay)
        if (hasBackground_ && backgroundImage_.w > 0 && backgroundImage_.h > 0) {
            DisplayWidget::alphaBlit(backgroundImage_, bounds_, framebuffer, fbWidth, fbHeight);
        } else {
            const unsigned char bgColor[] = {240, 240, 240, 255};  // Light gray BGRA
            const unsigned char borderColor[] = {60, 60, 60, 255}; // Dark gray BGRA

            for (int py = bounds_.y; py < bounds_.y + bounds_.h && py < fbHeight; ++py) {
                for (int px = bounds_.x; px < bounds_.x + bounds_.w && px < fbWidth; ++px) {
                    if (px < 0 || py < 0) continue;

                    size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;

                    // Border (5 pixels)
                    if (px < bounds_.x + 5 || px >= bounds_.x + bounds_.w - 5 ||
                        py < bounds_.y + 5 || py >= bounds_.y + bounds_.h - 5) {
                        framebuffer[idx + 0] = borderColor[0];
                        framebuffer[idx + 1] = borderColor[1];
                        framebuffer[idx + 2] = borderColor[2];
                        framebuffer[idx + 3] = borderColor[3];
                    } else {
                        framebuffer[idx + 0] = bgColor[0];
                        framebuffer[idx + 1] = bgColor[1];
                        framebuffer[idx + 2] = bgColor[2];
                        framebuffer[idx + 3] = bgColor[3];
                    }
                }
            }
        }
        
        // Draw title (simplified - use matrix_display for real text)
        // drawTextPlaceholder(framebuffer, fbWidth, fbHeight, "Appareils Bluetooth", bounds_.x + 50, bounds_.y + 15);
        
        // Draw device list with matrix text lines
        const Layout layout = computeLayout();
        if (layout.visibleLines > 0 && layout.lineHeight > 0 && waitingForList_) {
            const Rect lineRect = getLineRect(layout, layout.centerLine);
            const std::string label = "Veuillez patienter - Recherche des peripheriques Bluetooth";
            Image lineImg = renderMatrixScroll(label,
                                               lineRect.w,
                                               lineRect.h,
                                               loadingTick_,
                                               3,
                                               true,
                                               matrixConfig_);
            DisplayWidget::alphaBlit(lineImg, lineRect, framebuffer, fbWidth, fbHeight);
            return;
        }
        if (layout.visibleLines > 0 && layout.lineHeight > 0) {
            for (int line = 0; line < layout.visibleLines; ++line) {
                int index = scrollOffset_ + line;
                if (index < 0 || index >= static_cast<int>(devices_.size())) {
                    continue;
                }

                const Rect lineRect = getLineRect(layout, line);

                const bool isActive = (index == selectedIndex_);
                if (isActive) {
                    fillRectAlpha(framebuffer, fbWidth, fbHeight,
                                  lineRect.x, lineRect.y,
                                  lineRect.w, lineRect.h,
                                  80, 130, 255, 140);
                }

                const std::string label = formatDeviceLabel(devices_[index]);
                Image lineImg = renderMatrixLine(label, lineRect.w, lineRect.h, matrixConfig_,
                                                 isActive, devices_[index].connected);
                DisplayWidget::alphaBlit(lineImg, lineRect, framebuffer, fbWidth, fbHeight);
            }
        }
        
        // Draw semi-transparent black background overlay ONLY around the popup (not over popup itself)
        for (int py = 0; py < fbHeight; ++py) {
            for (int px = 0; px < fbWidth; ++px) {
                // Skip pixels inside the popup bounds (let the popup content show through clearly)
                if (px >= bounds_.x && px < bounds_.x + bounds_.w &&
                    py >= bounds_.y && py < bounds_.y + bounds_.h) {
                    continue;
                }
                
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                // Darken background outside popup (50% black overlay)
                framebuffer[idx + 0] = framebuffer[idx + 0] / 2;
                framebuffer[idx + 1] = framebuffer[idx + 1] / 2;
                framebuffer[idx + 2] = framebuffer[idx + 2] / 2;
            }
        }
    }
    
    void setDeviceSelectCallback(DeviceSelectCallback callback) {
        onDeviceSelect_ = callback;
    }

    void setAutoRemoteControlPairCallback(AutoRemoteControlPairCallback callback) {
        onAutoRemoteControlPair_ = callback;
    }

    void setBackgroundImage(const Image& image) {
        backgroundImage_ = image;
        hasBackground_ = (backgroundImage_.w > 0 && backgroundImage_.h > 0);
    }

    void setPreferredDeviceAddress(const std::string& address) {
        preferredAddress_ = address;
    }

    void setMessageLayout(const std::vector<MessageLine>& lines, float zoom) {
        messageLines_ = lines;
        messageZoom_ = (zoom > 0.0f) ? zoom : 1.0f;
        hasMessageLayout_ = !messageLines_.empty();
        updateMessageLineHeight();
        applyZoomToMatrixConfig();
    }

    void setDrawSeparators(bool draw) {
        drawSeparators_ = draw;
    }

    bool isWaitingForList() const {
        return waitingForList_;
    }

    bool updateWaitingTimeout(int timeoutMs) {
        if (!visible_ || !waitingForList_ || timeoutMs <= 0) return false;

        const auto now = std::chrono::steady_clock::now();
        if (waitingSince_.time_since_epoch().count() == 0) {
            waitingSince_ = now;
            return false;
        }

        if (now - waitingSince_ >= std::chrono::milliseconds(timeoutMs)) {
            hide();
            return true;
        }

        return false;
    }

    bool updateAnimation() {
        if (!visible_ || !waitingForList_) return false;
        ++loadingTick_;
        return true;
    }

    bool updateClose() {
        if (!visible_ || !closePending_) return false;
        if (std::chrono::steady_clock::now() >= closeDeadline_) {
            hide();
            return true;
        }
        return false;
    }
    
    bool isClosing() const {
        return closePending_;
    }
    
    std::vector<BluetoothDeviceItem>& getDevices() { return devices_; }

    bool isCancelSelection(int deviceIndex) const {
        if (deviceIndex < 0 || deviceIndex >= static_cast<int>(devices_.size())) {
            return false;
        }
        return !devices_.empty() && deviceIndex == static_cast<int>(devices_.size()) - 1;
    }
    
    void scheduleClose(int delayMs) {
        closePending_ = true;
        closeDeadline_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(delayMs);
    }
    
private:
    struct Layout {
        int areaX{0};
        int areaY{0};
        int areaW{0};
        int areaH{0};
        int lineHeight{0};
        int visibleLines{0};
        int centerLine{0};
        std::vector<int> lineXs;
        std::vector<int> lineYs;
    };

    std::vector<BluetoothDeviceItem> devices_;
    int selectedIndex_;
    int scrollOffset_;
    DeviceSelectCallback onDeviceSelect_;
    AutoRemoteControlPairCallback onAutoRemoteControlPair_;
    Image backgroundImage_{};
    bool hasBackground_;
    MatrixConfig matrixConfig_{};
    bool drawSeparators_{true};
    int scrollRemainder_;
    int lastTouchX_;
    int lastTouchY_;
    bool isDragging_;
    bool closePending_;
    std::chrono::steady_clock::time_point closeDeadline_;
    std::string preferredAddress_;
    bool centeredFirst_{false};
    bool waitingForList_;
    int loadingTick_;
    std::chrono::steady_clock::time_point waitingSince_;
    std::chrono::steady_clock::time_point listShownAt_;
    std::vector<MessageLine> messageLines_{};
    float messageZoom_{1.0f};
    int messageLineHeight_{0};
    bool hasMessageLayout_{false};


    Layout computeLayout() const {
        Layout layout;
        const int paddingX = 10;
        const int paddingY = 10;
        layout.areaX = bounds_.x + paddingX;
        layout.areaY = bounds_.y + paddingY;
        layout.areaW = std::max(0, bounds_.w - paddingX * 2);
        layout.areaH = std::max(0, bounds_.h - paddingY * 2);
        layout.visibleLines = 5;
        layout.lineHeight = layout.visibleLines > 0 ? std::max(1, layout.areaH / layout.visibleLines) : 0;
        layout.centerLine = 2;

        if (hasMessageLayout_) {
            layout.visibleLines = static_cast<int>(messageLines_.size());
            layout.centerLine = layout.visibleLines > 0 ? layout.visibleLines / 2 : 0;
            layout.lineHeight = messageLineHeight_ > 0
                                    ? messageLineHeight_
                                    : (layout.visibleLines > 0 ? std::max(1, layout.areaH / layout.visibleLines) : 0);
            layout.lineXs.reserve(messageLines_.size());
            layout.lineYs.reserve(messageLines_.size());
            for (const auto& line : messageLines_) {
                layout.lineXs.push_back(line.x);
                layout.lineYs.push_back(line.y);
            }
        }
        return layout;
    }

    Rect getLineRect(const Layout& layout, int line) const {
        Rect rect;
        rect.x = (hasMessageLayout_ && line >= 0 && line < static_cast<int>(layout.lineXs.size()))
                     ? layout.lineXs[line]
                     : layout.areaX;
        rect.y = (hasMessageLayout_ && line >= 0 && line < static_cast<int>(layout.lineYs.size()))
                     ? layout.lineYs[line]
                     : layout.areaY + line * layout.lineHeight;
        rect.h = layout.lineHeight;
        if (hasMessageLayout_) {
            const int rightPadding = 10;
            rect.w = std::max(0, bounds_.x + bounds_.w - rightPadding - rect.x);
        } else {
            rect.w = layout.areaW;
        }
        return rect;
    }

    void updateMessageLineHeight() {
        if (messageLines_.size() < 2) {
            messageLineHeight_ = 0;
            return;
        }

        int minDelta = 0;
        for (size_t i = 1; i < messageLines_.size(); ++i) {
            int delta = messageLines_[i].y - messageLines_[i - 1].y;
            if (delta > 0 && (minDelta == 0 || delta < minDelta)) {
                minDelta = delta;
            }
        }
        messageLineHeight_ = minDelta;
    }

    void applyZoomToMatrixConfig() {
        MatrixConfig base{};
        const float zoom = messageZoom_;
        base.dotSize = std::max(1, static_cast<int>(std::lround(base.dotSize * zoom)));
        base.dotGap = std::max(0, static_cast<int>(std::lround(base.dotGap * zoom)));
        base.charGap = std::max(0, static_cast<int>(std::lround(base.charGap * zoom)));
        base.scrollSpeedPx = std::max(1, static_cast<int>(std::lround(base.scrollSpeedPx * zoom)));
        base.drawSeparators = drawSeparators_;
        matrixConfig_ = base;
    }

    void updateScrollOffset() {
        const Layout layout = computeLayout();
        if (layout.visibleLines <= 0 || devices_.empty() || selectedIndex_ < 0) {
            scrollOffset_ = 0;
            return;
        }
        int minOffset = -layout.centerLine;
        int maxOffset = std::max(0, static_cast<int>(devices_.size()) - 1 - layout.centerLine);
        int targetOffset = selectedIndex_ - layout.centerLine;
        if (centeredFirst_ && selectedIndex_ == 0) {
            targetOffset = minOffset;
        }
        scrollOffset_ = std::clamp(targetOffset, minOffset, maxOffset);
    }

    void scrollBy(int deltaLines) {
        if (devices_.empty() || selectedIndex_ < 0) return;
        selectedIndex_ = std::clamp(selectedIndex_ + deltaLines, 0, static_cast<int>(devices_.size()) - 1);
        centeredFirst_ = false;
        updateScrollOffset();
    }

    void applyPreferredSelection() {
        centeredFirst_ = false;
        if (devices_.empty()) {
            selectedIndex_ = -1;
            return;
        }

        if (!preferredAddress_.empty()) {
            for (size_t i = 0; i < devices_.size(); ++i) {
                if (devices_[i].address == preferredAddress_ || devices_[i].name == preferredAddress_) {
                    selectedIndex_ = static_cast<int>(i);
                    return;
                }
            }
        }

        selectedIndex_ = 0;
        centeredFirst_ = true;
    }

    static void fillRectAlpha(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                              int x, int y, int w, int h,
                              uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (w <= 0 || h <= 0) return;
        for (int py = y; py < y + h; ++py) {
            if (py < 0 || py >= fbHeight) continue;
            for (int px = x; px < x + w; ++px) {
                if (px < 0 || px >= fbWidth) continue;
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                uint8_t db = framebuffer[idx + 0];
                uint8_t dg = framebuffer[idx + 1];
                uint8_t dr = framebuffer[idx + 2];
                uint8_t invA = static_cast<uint8_t>(255 - a);
                framebuffer[idx + 0] = static_cast<uint8_t>((b * a + db * invA) / 255);
                framebuffer[idx + 1] = static_cast<uint8_t>((g * a + dg * invA) / 255);
                framebuffer[idx + 2] = static_cast<uint8_t>((r * a + dr * invA) / 255);
                framebuffer[idx + 3] = 255;
            }
        }
    }

    static std::string formatDeviceLabel(const BluetoothDeviceItem& item) {
        if (!item.name.empty()) return item.name;
        return item.address;
    }

    static Image renderMatrixLine(const std::string& text, int areaW, int areaH, MatrixConfig cfg,
                                  bool active, bool connected) {
        Image img;
        img.w = std::max(1, areaW);
        img.h = std::max(1, areaH);
        img.bgra.assign(static_cast<size_t>(img.w) * img.h * 4, 0);

        if (active) {
            cfg.r = 255;
            cfg.g = 255;
            cfg.b = 255;
        }

        const int gW = glyphWidthPx(cfg);
        const int gH = glyphHeightPx(cfg);
        const int ds = scaledDotSize(cfg);
        const int dg = scaledDotGap(cfg);
        const int linkW = 7 * ds + 6 * dg;
        const int iconW = connected ? (linkW + 10) : 0;
        const int availableW = std::max(0, areaW - iconW);
        const int textWidthPx = text.empty() ? 0 : static_cast<int>(text.size()) * (gW + cfg.charGap + scaledDotSize(cfg)) - (cfg.charGap + scaledDotSize(cfg));
        if (textWidthPx <= 0) return img;

        int cursorX = (availableW - textWidthPx) / 2 + iconW;
        int cursorY = (areaH - gH) / 2 + 6;

        if (connected) {
            MatrixConfig iconCfg = cfg;
            iconCfg.r = 60;
            iconCfg.g = 255;
            iconCfg.b = 60;
            int iconX = 6;
            int iconY = cursorY;
            drawLinkIcon(img, iconX, iconY, iconCfg);
        }

        for (char c : text) {
            drawGlyph(img, c, cursorX, cursorY, cfg);
            cursorX += gW + cfg.charGap;
            if (cfg.drawSeparators) {
                drawVerticalSeparator(img, cursorX, cursorY, cfg);
            }
            cursorX += scaledDotSize(cfg);
        }

        return img;
    }

    static void drawLinkIcon(Image& img, int originX, int originY, const MatrixConfig& cfg) {
        static const uint8_t pattern[7] = {
            0b0110110,
            0b1001001,
            0b1000001,
            0b0111110,
            0b1000001,
            0b1001001,
            0b0110110
        };
        const int ds = scaledDotSize(cfg);
        const int dg = scaledDotGap(cfg);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 7; ++col) {
                if ((pattern[row] >> (6 - col)) & 0x1) {
                    int baseX = originX + col * (ds + dg);
                    int baseY = originY + row * (ds + dg);
                    for (int dy = 0; dy < ds; ++dy) {
                        for (int dx = 0; dx < ds; ++dx) {
                            plotDot(img, baseX + dx, baseY + dy, cfg.b, cfg.g, cfg.r, cfg.a);
                        }
                    }
                }
            }
        }
    }
};

class BluetoothPinPopupWindow : public Widget {
public:
    using SubmitCallback = std::function<void(const std::string& pinCode)>;

    BluetoothPinPopupWindow(const std::string& name, const Rect& bounds)
        : Widget(name, bounds) {
        visible_ = false;
        buildKeyRects();
    }

    void show() {
        pinCode_.clear();
        pressedKeyIndex_ = -1;
        visible_ = true;
    }

    void hide() {
        pinCode_.clear();
        pressedKeyIndex_ = -1;
        visible_ = false;
    }

    bool handleTouch(int x, int y) override {
        if (!visible_ || !enabled_ || !contains(x, y)) {
            return false;
        }

        pressedKeyIndex_ = keyIndexAt(x, y);
        return true;
    }

    bool handleTouchMove(int x, int y) {
        if (!visible_ || !enabled_) {
            return false;
        }
        pressedKeyIndex_ = keyIndexAt(x, y);
        return contains(x, y);
    }

    bool handleTouchUp(int x, int y) {
        if (!visible_ || !enabled_ || !contains(x, y)) {
            pressedKeyIndex_ = -1;
            return false;
        }

        const int releasedIndex = keyIndexAt(x, y);
        if (releasedIndex >= 0 && releasedIndex == pressedKeyIndex_) {
            activateKey(releasedIndex);
        }

        pressedKeyIndex_ = -1;
        return true;
    }

    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) {
            return;
        }

        for (int py = 0; py < fbHeight; ++py) {
            for (int px = 0; px < fbWidth; ++px) {
                if (px >= bounds_.x && px < bounds_.x + bounds_.w &&
                    py >= bounds_.y && py < bounds_.y + bounds_.h) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                framebuffer[idx + 0] = framebuffer[idx + 0] / 2;
                framebuffer[idx + 1] = framebuffer[idx + 1] / 2;
                framebuffer[idx + 2] = framebuffer[idx + 2] / 2;
            }
        }

        fillRect(framebuffer, fbWidth, fbHeight,
                 bounds_.x, bounds_.y, bounds_.w, bounds_.h,
                 36, 36, 36, 255);
        drawBorder(framebuffer, fbWidth, fbHeight,
                   bounds_.x, bounds_.y, bounds_.w, bounds_.h,
                   2, 200, 200, 200, 255);

        const int titleX = bounds_.x + 20;
        const int titleY = bounds_.y + 16;
        SimpleTextRenderer::drawText("Code Bluetooth (6 chiffres)", titleX, titleY,
                                     framebuffer, fbWidth, fbHeight, 255, 255, 255);

        const int displayX = bounds_.x + 20;
        const int displayY = bounds_.y + 44;
        const int displayW = bounds_.w - 40;
        const int displayH = 28;
        fillRect(framebuffer, fbWidth, fbHeight,
                 displayX, displayY, displayW, displayH,
                 20, 20, 20, 255);
        drawBorder(framebuffer, fbWidth, fbHeight,
                   displayX, displayY, displayW, displayH,
                   1, 130, 130, 130, 255);

        const std::string visiblePin = pinCode_ + std::string(std::max(0, 6 - static_cast<int>(pinCode_.size())), '_');
        SimpleTextRenderer::drawText(visiblePin, displayX + 10, displayY + 10,
                                     framebuffer, fbWidth, fbHeight, 120, 220, 255);

        for (size_t i = 0; i < keys_.size(); ++i) {
            const auto& key = keys_[i];
            const bool pressed = (static_cast<int>(i) == pressedKeyIndex_);
            if (pressed) {
                fillRect(framebuffer, fbWidth, fbHeight,
                         key.rect.x, key.rect.y, key.rect.w, key.rect.h,
                         110, 110, 110, 255);
            } else {
                fillRect(framebuffer, fbWidth, fbHeight,
                         key.rect.x, key.rect.y, key.rect.w, key.rect.h,
                         66, 66, 66, 255);
            }
            drawBorder(framebuffer, fbWidth, fbHeight,
                       key.rect.x, key.rect.y, key.rect.w, key.rect.h,
                       1, 170, 170, 170, 255);

            const int textX = key.rect.x + std::max(4, key.rect.w / 2 - static_cast<int>(key.label.size()) * 3);
            const int textY = key.rect.y + std::max(6, key.rect.h / 2 - 4);
            SimpleTextRenderer::drawText(key.label, textX, textY,
                                         framebuffer, fbWidth, fbHeight, 255, 255, 255);
        }
    }

    void setSubmitCallback(SubmitCallback callback) {
        submitCallback_ = callback;
    }

private:
    struct KeySpec {
        Rect rect;
        std::string label;
        char value;
        bool isClear;
        bool isValidate;
    };

    std::vector<KeySpec> keys_;
    std::string pinCode_;
    int pressedKeyIndex_{-1};
    SubmitCallback submitCallback_;

    void buildKeyRects() {
        keys_.clear();

        const int outerPadX = 20;
        const int topOffset = 84;
        const int keypadAreaX = bounds_.x + outerPadX;
        const int keypadAreaY = bounds_.y + topOffset;
        const int keypadAreaW = bounds_.w - outerPadX * 2;
        const int keypadAreaH = bounds_.h - topOffset - 16;

        const int cols = 3;
        const int rows = 4;
        const int gap = 10;
        const int keyW = std::max(24, (keypadAreaW - gap * (cols - 1)) / cols);
        const int keyH = std::max(24, (keypadAreaH - gap * (rows - 1)) / rows);

        auto pushKey = [this, keypadAreaX, keypadAreaY, keyW, keyH, gap](int row, int col,
                                                                           const std::string& label,
                                                                           char value,
                                                                           bool isClear,
                                                                           bool isValidate) {
            KeySpec key;
            key.rect.x = keypadAreaX + col * (keyW + gap);
            key.rect.y = keypadAreaY + row * (keyH + gap);
            key.rect.w = keyW;
            key.rect.h = keyH;
            key.label = label;
            key.value = value;
            key.isClear = isClear;
            key.isValidate = isValidate;
            keys_.push_back(key);
        };

        pushKey(0, 0, "1", '1', false, false);
        pushKey(0, 1, "2", '2', false, false);
        pushKey(0, 2, "3", '3', false, false);
        pushKey(1, 0, "4", '4', false, false);
        pushKey(1, 1, "5", '5', false, false);
        pushKey(1, 2, "6", '6', false, false);
        pushKey(2, 0, "7", '7', false, false);
        pushKey(2, 1, "8", '8', false, false);
        pushKey(2, 2, "9", '9', false, false);
        pushKey(3, 0, "EFF", '\0', true, false);
        pushKey(3, 1, "0", '0', false, false);
        pushKey(3, 2, "OK", '\0', false, true);
    }

    int keyIndexAt(int x, int y) const {
        for (size_t i = 0; i < keys_.size(); ++i) {
            const auto& rect = keys_[i].rect;
            if (x >= rect.x && x < rect.x + rect.w &&
                y >= rect.y && y < rect.y + rect.h) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    void activateKey(int index) {
        if (index < 0 || index >= static_cast<int>(keys_.size())) {
            return;
        }

        const KeySpec& key = keys_[index];
        if (key.isClear) {
            if (!pinCode_.empty()) {
                pinCode_.pop_back();
            }
            return;
        }

        if (key.isValidate) {
            if (pinCode_.size() == 6 && submitCallback_) {
                submitCallback_(pinCode_);
            }
            return;
        }

        if (std::isdigit(static_cast<unsigned char>(key.value)) && pinCode_.size() < 6) {
            pinCode_.push_back(key.value);
        }
    }

    static void fillRect(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                         int x, int y, int w, int h,
                         uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (w <= 0 || h <= 0) {
            return;
        }
        for (int py = y; py < y + h; ++py) {
            if (py < 0 || py >= fbHeight) {
                continue;
            }
            for (int px = x; px < x + w; ++px) {
                if (px < 0 || px >= fbWidth) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                framebuffer[idx + 0] = b;
                framebuffer[idx + 1] = g;
                framebuffer[idx + 2] = r;
                framebuffer[idx + 3] = a;
            }
        }
    }

    static void drawBorder(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                           int x, int y, int w, int h,
                           int thickness,
                           uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (thickness <= 0) {
            return;
        }

        fillRect(framebuffer, fbWidth, fbHeight, x, y, w, thickness, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x, y + h - thickness, w, thickness, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x, y, thickness, h, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x + w - thickness, y, thickness, h, b, g, r, a);
    }
};


class IRLearningPopupWindow : public Widget {
public:
    using ActionCallback = std::function<void()>;

    IRLearningPopupWindow(const std::string& name, const Rect& bounds)
        : Widget(name, bounds) {
        visible_ = false;
        matrixTextConfig_.r = 255;
        matrixTextConfig_.g = 240;
        matrixTextConfig_.b = 40;
        matrixTextConfig_.dotSize = 2;
        matrixTextConfig_.dotGap = 1;
        matrixTextConfig_.charGap = 2;
        matrixTextConfig_.drawSeparators = false;
        matrixTextConfig_.scrollSpeedPx = 8;
        commands_ = {
            "Lecture / Pause",
            "Stop",
            "Suivant",
            "Precedent",
            "Ejecter",
            "Volume +",
            "Volume -",
            "Muet",
            "Marche / Arret"
        };
        currentButton_ = commands_.empty() ? std::string() : commands_.front();
    }

    void showLearning() {
        visible_ = true;
        showDecision_ = false;
        statusMessage_ = "Appuyez sur les touches de la telecommande";
        currentStep_ = 0;
        totalSteps_ = static_cast<int>(commands_.size());
        currentButton_ = commands_.empty() ? std::string() : commands_.front();
        selectedChoice_ = 0;
        pressedChoice_ = -1;
        matrixTick_ = 0;
    }

    void hide() {
        visible_ = false;
        showDecision_ = false;
        statusMessage_.clear();
        currentButton_.clear();
        pressedChoice_ = -1;
    }

    void setActions(ActionCallback onValidate, ActionCallback onCancel) {
        onValidate_ = std::move(onValidate);
        onCancel_ = std::move(onCancel);
    }

    void updateStep(const std::string& buttonName, int stepIndex, int totalSteps) {
        visible_ = true;
        showDecision_ = false;
        currentButton_ = buttonName;
        currentStep_ = std::max(0, stepIndex);
        totalSteps_ = std::max(totalSteps, static_cast<int>(commands_.size()));
        statusMessage_ = "Commande detectee, continuer...";
    }

    void showDecision() {
        visible_ = true;
        showDecision_ = true;
        pressedChoice_ = -1;
        selectedChoice_ = 0;
        statusMessage_ = "Apprentissage termine. Confirmer ?";
        currentStep_ = std::max(totalSteps_, static_cast<int>(commands_.size()));
        matrixTick_ = 0;
    }

    void showCancelled() {
        visible_ = true;
        showDecision_ = false;
        statusMessage_ = "Apprentissage annule";
        currentButton_.clear();
    }

    bool handleTouch(int x, int y) override {
        if (!visible_ || !enabled_ || !contains(x, y)) {
            return false;
        }

        pressedChoice_ = choiceIndexAt(x, y);
        return true;
    }

    bool handleTouchMove(int x, int y) {
        if (!visible_ || !enabled_) {
            return false;
        }
        pressedChoice_ = choiceIndexAt(x, y);
        return contains(x, y);
    }

    bool handleTouchUp(int x, int y) {
        if (!visible_ || !enabled_) {
            pressedChoice_ = -1;
            return false;
        }

        if (!contains(x, y)) {
            pressedChoice_ = -1;
            return contains(x, y);
        }

        const int releasedChoice = choiceIndexAt(x, y);
        if (releasedChoice >= 0 && releasedChoice == pressedChoice_) {
            selectedChoice_ = releasedChoice;
            if (selectedChoice_ == 0) {
                if (showDecision_ && onValidate_) {
                    onValidate_();
                }
            } else {
                if (onCancel_) {
                    onCancel_();
                }
            }
        }

        pressedChoice_ = -1;
        return true;
    }

    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) {
            return;
        }

        ++matrixTick_;

        const unsigned char bgColor[] = {28, 28, 28, 255};
        const unsigned char borderColor[] = {220, 220, 220, 255};
        for (int py = bounds_.y; py < bounds_.y + bounds_.h && py < fbHeight; ++py) {
            for (int px = bounds_.x; px < bounds_.x + bounds_.w && px < fbWidth; ++px) {
                if (px < 0 || py < 0) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                if (px < bounds_.x + 5 || px >= bounds_.x + bounds_.w - 5 ||
                    py < bounds_.y + 5 || py >= bounds_.y + bounds_.h - 5) {
                    framebuffer[idx + 0] = borderColor[0];
                    framebuffer[idx + 1] = borderColor[1];
                    framebuffer[idx + 2] = borderColor[2];
                    framebuffer[idx + 3] = borderColor[3];
                } else {
                    framebuffer[idx + 0] = bgColor[0];
                    framebuffer[idx + 1] = bgColor[1];
                    framebuffer[idx + 2] = bgColor[2];
                    framebuffer[idx + 3] = bgColor[3];
                }
            }
        }

        const int paddingX = 10;
        const int paddingY = 10;
        const int lineGap = 2;
        const int decisionArea = 64;
        const int areaX = bounds_.x + paddingX;
        const int areaY = bounds_.y + paddingY;
        const int areaW = std::max(0, bounds_.w - 2 * paddingX);
        const int areaH = std::max(0, bounds_.h - 2 * paddingY - decisionArea);

        const int totalLines = 4;
        int lineH = (totalLines > 0) ? std::max(16, (areaH - (totalLines - 1) * lineGap) / totalLines) : 0;

        if (lineH > 0 && areaW > 0) {
            int row = 0;
            auto drawRow = [&](const std::string& text,
                               bool active,
                               bool scrolling,
                               const MatrixConfig& cfg,
                               uint8_t hb,
                               uint8_t hg,
                               uint8_t hr,
                               uint8_t ha) {
                Rect lineRect{areaX, areaY + row * (lineH + lineGap), areaW, lineH};
                if (active) {
                    fillRectAlpha(framebuffer, fbWidth, fbHeight,
                                  lineRect.x, lineRect.y, lineRect.w, lineRect.h,
                                  hb, hg, hr, ha);
                }
                drawMatrixPrompt(framebuffer, fbWidth, fbHeight,
                                 lineRect, text, scrolling, 2 + row, cfg);
                ++row;
            };

            MatrixConfig titleCfg = matrixTextConfig_;
            titleCfg.r = 255;
            titleCfg.g = 255;
            titleCfg.b = 255;
            drawRow("LEARN RC", true, false, titleCfg, 20, 20, 20, 220);

            MatrixConfig questionCfg = matrixTextConfig_;
            questionCfg.r = 255;
            questionCfg.g = 255;
            questionCfg.b = 255;
            drawRow(buildQuestionText(), true, true, questionCfg, 25, 90, 220, 220);

            MatrixConfig statusCfg = matrixTextConfig_;
            statusCfg.r = 210;
            statusCfg.g = 255;
            statusCfg.b = 210;
            drawRow(buildStatusLineText(), false, false, statusCfg, 30, 30, 30, 220);

        }

        const Rect validateRect = getChoiceRect(0);
        const Rect cancelRect = getChoiceRect(1);

        const bool validateSelected = (selectedChoice_ == 0 || pressedChoice_ == 0) && showDecision_;
        const bool cancelSelected = (selectedChoice_ == 1 || pressedChoice_ == 1);

        drawChoice(framebuffer, fbWidth, fbHeight, validateRect, "VALIDER", validateSelected, showDecision_);
        drawChoice(framebuffer, fbWidth, fbHeight, cancelRect, "ANNULER", cancelSelected, true);

        for (int py = 0; py < fbHeight; ++py) {
            for (int px = 0; px < fbWidth; ++px) {
                if (px >= bounds_.x && px < bounds_.x + bounds_.w &&
                    py >= bounds_.y && py < bounds_.y + bounds_.h) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                framebuffer[idx + 0] = framebuffer[idx + 0] / 2;
                framebuffer[idx + 1] = framebuffer[idx + 1] / 2;
                framebuffer[idx + 2] = framebuffer[idx + 2] / 2;
            }
        }
    }
private:
    std::vector<std::string> commands_;
    std::string statusMessage_;
    std::string currentButton_;
    MatrixConfig matrixTextConfig_{};
    int matrixTick_{0};
    int currentStep_{0};
    int totalSteps_{0};
    bool showDecision_{false};
    int selectedChoice_{0};
    int pressedChoice_{-1};
    ActionCallback onValidate_;
    ActionCallback onCancel_;

    Rect getChoiceRect(int index) const {
        const int boxW = std::max(160, (bounds_.w - 60) / 2);
        const int boxH = 70;
        const int totalW = boxW * 2 + 20;
        const int startX = bounds_.x + (bounds_.w - totalW) / 2;
        const int y = bounds_.y + bounds_.h - boxH - 10;
        Rect r;
        r.x = startX + index * (boxW + 20);
        r.y = y;
        r.w = boxW;
        r.h = boxH;
        return r;
    }

    int choiceIndexAt(int x, int y) const {
        for (int i = 0; i < 2; ++i) {
            const Rect r = getChoiceRect(i);
            if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) {
                return i;
            }
        }
        return -1;
    }

    static std::string sanitizeMatrixText(const std::string& input) {
        std::string out;
        out.reserve(input.size());
        for (unsigned char c : input) {
            if (c >= 32 && c <= 126) {
                out.push_back(static_cast<char>(c));
            } else {
                out.push_back(' ');
            }
        }
        return out;
    }

    std::string buildQuestionText() const {
        if (showDecision_) {
            return "CONFIRMER L APPRENTISSAGE ?";
        }
        if (!currentButton_.empty()) {
            return "APPUYEZ SUR : " + sanitizeMatrixText(currentButton_);
        }
        if (!statusMessage_.empty()) {
            return sanitizeMatrixText(statusMessage_);
        }
        return "APPUYEZ SUR UNE TOUCHE";
    }

    std::string buildProgressText() const {
        const int safeTotal = std::max(1, totalSteps_);
        const int safeStep = std::max(0, std::min(currentStep_, safeTotal));
        return "ETAPE " + std::to_string(safeStep) + " / " + std::to_string(safeTotal);
    }

    std::string buildRequestedCommandText() const {
        if (showDecision_) {
            return "APPRENTISSAGE TERMINE";
        }
        if (!currentButton_.empty()) {
            return "COMMANDE : " + sanitizeMatrixText(currentButton_);
        }
        const int safeIndex = std::max(0, std::min(currentStep_, static_cast<int>(commands_.size()) - 1));
        if (!commands_.empty()) {
            return "COMMANDE : " + sanitizeMatrixText(commands_[static_cast<size_t>(safeIndex)]);
        }
        return "COMMANDE : INCONNUE";
    }

    std::string buildStatusLineText() const {
        if (showDecision_) {
            return "CHOISISSEZ VALIDER OU ANNULER";
        }
        return "APPUYEZ SUR LA COMMANDE DEMANDEE";
    }

    void drawMatrixPrompt(std::vector<unsigned char>& framebuffer,
                          int fbWidth,
                          int fbHeight,
                          const Rect& rect,
                          const std::string& text,
                          bool scrolling,
                          int displayZone,
                          const MatrixConfig& cfg) const {
        if (rect.w <= 0 || rect.h <= 0) {
            return;
        }

        Image lineImg = renderMatrixScroll(sanitizeMatrixText(text),
                                           rect.w,
                                           rect.h,
                                           matrixTick_,
                                           displayZone,
                                           scrolling,
                                           cfg);
        DisplayWidget::alphaBlit(lineImg, rect, framebuffer, fbWidth, fbHeight);
    }

    static void fillRectAlpha(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                              int x, int y, int w, int h,
                              uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (w <= 0 || h <= 0) {
            return;
        }
        for (int py = y; py < y + h; ++py) {
            if (py < 0 || py >= fbHeight) {
                continue;
            }
            for (int px = x; px < x + w; ++px) {
                if (px < 0 || px >= fbWidth) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                uint8_t db = framebuffer[idx + 0];
                uint8_t dg = framebuffer[idx + 1];
                uint8_t dr = framebuffer[idx + 2];
                uint8_t invA = static_cast<uint8_t>(255 - a);
                framebuffer[idx + 0] = static_cast<uint8_t>((b * a + db * invA) / 255);
                framebuffer[idx + 1] = static_cast<uint8_t>((g * a + dg * invA) / 255);
                framebuffer[idx + 2] = static_cast<uint8_t>((r * a + dr * invA) / 255);
                framebuffer[idx + 3] = 255;
            }
        }
    }

    static void drawChoice(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                           const Rect& rect, const std::string& label, bool selected, bool enabled) {
        if (!enabled) {
            fillRect(framebuffer, fbWidth, fbHeight,
                     rect.x, rect.y, rect.w, rect.h,
                                         22, 22, 22, 255);
            drawBorder(framebuffer, fbWidth, fbHeight,
                       rect.x, rect.y, rect.w, rect.h,
                                             1, 90, 90, 90, 255);
        } else if (selected) {
            fillRect(framebuffer, fbWidth, fbHeight,
                     rect.x, rect.y, rect.w, rect.h,
                                         20, 140, 35, 255);
            drawBorder(framebuffer, fbWidth, fbHeight,
                       rect.x, rect.y, rect.w, rect.h,
                                             2, 55, 255, 95, 255);
        } else {
            fillRect(framebuffer, fbWidth, fbHeight,
                     rect.x, rect.y, rect.w, rect.h,
                                         35, 35, 35, 255);
            drawBorder(framebuffer, fbWidth, fbHeight,
                       rect.x, rect.y, rect.w, rect.h,
                                             1, 210, 210, 210, 255);
        }

        MatrixConfig choiceCfg;
        choiceCfg.r = enabled ? 255 : 150;
        choiceCfg.g = enabled ? 255 : 150;
        choiceCfg.b = enabled ? 255 : 150;
        choiceCfg.dotSize = 2;
        choiceCfg.dotGap = 1;
        choiceCfg.charGap = 1;
        choiceCfg.drawSeparators = false;
        choiceCfg.scrollSpeedPx = 2;

        const Rect textRect{rect.x + 8, rect.y + 5, std::max(10, rect.w - 16), std::max(10, rect.h - 10)};
        Image txt = renderMatrixScroll(label,
                                       textRect.w,
                                       textRect.h,
                                       0,
                                       2,
                                       false,
                                       choiceCfg);
        DisplayWidget::alphaBlit(txt, textRect, framebuffer, fbWidth, fbHeight);
    }

    static void fillRect(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                         int x, int y, int w, int h,
                         uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (w <= 0 || h <= 0) {
            return;
        }
        for (int py = y; py < y + h; ++py) {
            if (py < 0 || py >= fbHeight) {
                continue;
            }
            for (int px = x; px < x + w; ++px) {
                if (px < 0 || px >= fbWidth) {
                    continue;
                }
                size_t idx = static_cast<size_t>(py) * fbWidth * 4 + px * 4;
                framebuffer[idx + 0] = b;
                framebuffer[idx + 1] = g;
                framebuffer[idx + 2] = r;
                framebuffer[idx + 3] = a;
            }
        }
    }

    static void drawBorder(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                           int x, int y, int w, int h,
                           int thickness,
                           uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
        if (thickness <= 0) {
            return;
        }

        fillRect(framebuffer, fbWidth, fbHeight, x, y, w, thickness, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x, y + h - thickness, w, thickness, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x, y, thickness, h, b, g, r, a);
        fillRect(framebuffer, fbWidth, fbHeight, x + w - thickness, y, thickness, h, b, g, r, a);
    }

};

// Suppression des redéfinitions inutiles de fonctions utilitaires à la fin du fichier.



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
    using LongPressCallback = std::function<void()>;
    
    InteractiveButton(const std::string& name, const Rect& bounds,
                      const Image& imageOn, const Image& imageOff,
                      char keyEvent = '\0', bool isPowerButton = false,
                      StateChangeCallback callback = nullptr,
                      bool isMomentary = false)
        : Button(name, bounds, imageOn, imageOff), keyEvent_(keyEvent),
          isPowerButton_(isPowerButton), onStateChange_(callback),
          isMomentary_(isMomentary), autoOffTime_(), longPressCallback_(nullptr),
          pressStartTime_(), isPressed_(false), longPressTriggered_(false) {}
    
    bool handleTouch(int x, int y) override {
        if (!enabled_) return false;
        
        if (x >= bounds_.x && x < bounds_.x + bounds_.w &&
            y >= bounds_.y && y < bounds_.y + bounds_.h) {
            
            // Start press timer for long-press detection
            if (!isPressed_) {
                isPressed_ = true;
                pressStartTime_ = std::chrono::steady_clock::now();
                longPressTriggered_ = false;
            }
            
            return true;
        }
        return false;
    }
    
    // Call this when touch is released
    void handleTouchRelease() {
        if (isPressed_) {
            auto pressDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - pressStartTime_
            ).count();
            
            isPressed_ = false;
            
            // If long press not already triggered and press < 3 seconds, do normal toggle
            if (!longPressTriggered_ && pressDuration < 3000) {
                toggle();
            }
            
            longPressTriggered_ = false;
        }
    }

    void cancelTouchPress() {
        isPressed_ = false;
        longPressTriggered_ = false;
    }
    
    // Check for long press - call from main loop
    bool checkLongPress() {
        if (isPressed_ && !longPressTriggered_) {
            auto pressDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - pressStartTime_
            ).count();
            
            if (pressDuration >= 3000) {
                longPressTriggered_ = true;
                if (longPressCallback_) {
                    longPressCallback_();
                }
                return true;
            }
        }
        return false;
    }
    
    void toggle() override {
        // For momentary buttons: always go ON and will auto-OFF later
        if (isMomentary_) {
            isOn_ = true;
            // NOTE: Command sending is handled by handleTouch() in the plugin, not here
            // Schedule auto-off after 1 second (1000ms)
            autoOffTime_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
            return;
        }
        
        // For toggle buttons (play, power): normal behavior
        isOn_ = !isOn_;
        
        // NOTE: Command sending is handled by handleTouch() in the plugin, not here
        // Call state change callback if set (for power button only)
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
    char getKeyEvent() const { return keyEvent_; }
    void setStateChangeCallback(StateChangeCallback callback) {
        onStateChange_ = callback;
    }
    void setLongPressCallback(LongPressCallback callback) {
        longPressCallback_ = callback;
    }
    bool isMomentary() const { return isMomentary_; }
    bool isCurrentlyPressed() const { return isPressed_; }

private:
    char keyEvent_;
    bool isPowerButton_;
    StateChangeCallback onStateChange_;
    bool isMomentary_;
    std::chrono::steady_clock::time_point autoOffTime_;
    LongPressCallback longPressCallback_;
    std::chrono::steady_clock::time_point pressStartTime_;
    bool isPressed_;
    bool longPressTriggered_;
};

// ============================================================================
// InteractiveButtonWithBase - Bouton interactif avec image de base
// ============================================================================

class InteractiveButtonWithBase : public ButtonWithBase {
public:
    using StateChangeCallback = std::function<void(bool isOn)>;
    using LongPressCallback = std::function<void()>;
    
    InteractiveButtonWithBase(const std::string& name, const Rect& bounds,
                              const Image& baseImage, const Image& imageOn, const Image& imageOff,
                              char keyEvent = '\0', bool isPowerButton = false,
                              StateChangeCallback callback = nullptr,
                              bool isMomentary = false)
        : ButtonWithBase(name, bounds, baseImage, imageOn, imageOff), keyEvent_(keyEvent),
          isPowerButton_(isPowerButton), onStateChange_(callback),
          isMomentary_(isMomentary), autoOffTime_(), longPressCallback_(nullptr),
          pressStartTime_(), isPressed_(false), longPressTriggered_(false) {}
    
    bool handleTouch(int x, int y) override {
        if (!enabled_) return false;
        
        if (x >= bounds_.x && x < bounds_.x + bounds_.w &&
            y >= bounds_.y && y < bounds_.y + bounds_.h) {
            
            // Start press timer for long-press detection
            if (!isPressed_) {
                isPressed_ = true;
                pressStartTime_ = std::chrono::steady_clock::now();
                longPressTriggered_ = false;
            }
            
            return true;
        }
        return false;
    }
    
    // Call this when touch is released
    void handleTouchRelease() {
        if (isPressed_) {
            auto pressDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - pressStartTime_
            ).count();
            
            isPressed_ = false;
            
            // If long press not already triggered and press < 3 seconds, do normal toggle
            if (!longPressTriggered_ && pressDuration < 3000) {
                toggle();
            }
            
            longPressTriggered_ = false;
        }
    }

    void cancelTouchPress() {
        isPressed_ = false;
        longPressTriggered_ = false;
    }
    
    // Check for long press - call from main loop
    bool checkLongPress() {
        if (isPressed_ && !longPressTriggered_) {
            auto pressDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - pressStartTime_
            ).count();
            
            if (pressDuration >= 3000) {
                longPressTriggered_ = true;
                if (longPressCallback_) {
                    longPressCallback_();
                }
                return true;
            }
        }
        return false;
    }
    
    void toggle() override {
        // For momentary buttons: always go ON and will auto-OFF later
        if (isMomentary_) {
            isOn_ = true;
            // NOTE: Command sending is handled by handleTouch() in the plugin, not here
            // Schedule auto-off after 1 second (1000ms)
            autoOffTime_ = std::chrono::steady_clock::now() + std::chrono::milliseconds(1000);
            return;
        }
        
        // For toggle buttons (play, power): normal behavior
        isOn_ = !isOn_;
        
        // NOTE: Command sending is handled by handleTouch() in the plugin, not here
        // Call state change callback if set (for power button only)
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
    char getKeyEvent() const { return keyEvent_; }
    void setStateChangeCallback(StateChangeCallback callback) {
        onStateChange_ = callback;
    }
    void setLongPressCallback(LongPressCallback callback) {
        longPressCallback_ = callback;
    }
    bool isMomentary() const { return isMomentary_; }
    bool isCurrentlyPressed() const { return isPressed_; }

private:
    char keyEvent_;
    bool isPowerButton_;
    StateChangeCallback onStateChange_;
    bool isMomentary_;
    std::chrono::steady_clock::time_point autoOffTime_;
    LongPressCallback longPressCallback_;
    std::chrono::steady_clock::time_point pressStartTime_;
    bool isPressed_;
    bool longPressTriggered_;
};

// ============================================================================
// Cover Art Display - Affiche la pochette d'album en vignette
// ============================================================================

class CoverArtDisplay : public DisplayWidget {
public:
    CoverArtDisplay(const std::string& name, const Rect& bounds, const Image& panelImage)
        : DisplayWidget(name, bounds, panelImage),
                    coverImage_(nullptr), hasCoverImage_(false), coverImageVisible_(true), iconScale_(0.85f) {}
    
    virtual ~CoverArtDisplay() = default;

    void setIconScale(float scale) { iconScale_ = scale; }

    // Render cover art image with background frame
    void render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) override {
        if (!visible_) return;
        // First render the background panel (cover.png)
        DisplayWidget::render(framebuffer, fbWidth, fbHeight);
        // Render cover art if available
        if (coverImageVisible_ && hasCoverImage_ && coverImage_) {
            // Calculate target size at iconScale percentage of the widget
            float scale = iconScale_;
            int maxWidth = static_cast<int>(bounds_.w * scale);
            int maxHeight = static_cast<int>(bounds_.h * scale);
            
            // Preserve aspect ratio of the cover image
            int targetW = maxWidth;
            int targetH = maxHeight;
            
            if (coverImage_->w > 0 && coverImage_->h > 0) {
                float imgAspectRatio = static_cast<float>(coverImage_->w) / coverImage_->h;
                float rectAspectRatio = static_cast<float>(maxWidth) / maxHeight;
                
                if (rectAspectRatio > imgAspectRatio) {
                    // Rectangle trop large, réduire la largeur
                    targetW = static_cast<int>(maxHeight * imgAspectRatio);
                } else {
                    // Rectangle trop haut, réduire la hauteur
                    targetH = static_cast<int>(maxWidth / imgAspectRatio);
                }
            }
            
            // Resize cover image if needed
            const Image* imgToDraw = coverImage_.get();
            Image scaledImg;
            if (coverImage_->w != targetW || coverImage_->h != targetH) {
                scaledImg = CoverArtDisplay::resizeImageBilinear(*coverImage_, targetW, targetH);
                imgToDraw = &scaledImg;
            }
            
            // Center the image in the widget bounds
            int offsetX = bounds_.x + (bounds_.w - targetW) / 2;
            int offsetY = bounds_.y + (bounds_.h - targetH) / 2;
            Rect centeredRect{offsetX, offsetY, targetW, targetH};
            alphaBlit(*imgToDraw, centeredRect, framebuffer, fbWidth, fbHeight);
        }
    }
    
    // Set cover art image
    void setCoverImage(const Image& image) {
        coverImage_ = std::make_shared<Image>(image);
        hasCoverImage_ = true;
    }
    
    // Clear cover art
    void clearCoverImage() {
        coverImage_ = nullptr;
        hasCoverImage_ = false;
    }

    void setCoverImageVisible(bool visible) { coverImageVisible_ = visible; }
    bool isCoverImageVisible() const { return coverImageVisible_; }
    
    bool hasCoverImage() const { return hasCoverImage_; }
    
    // Static method for bilinear image resizing (public for external use)
    static Image resizeImageBilinear(const Image& src, int newW, int newH);

private:
    std::shared_ptr<Image> coverImage_;
    bool hasCoverImage_;
    bool coverImageVisible_;
    float iconScale_{0.85f};
};

// Static method implementation for bilinear image resizing
inline Image CoverArtDisplay::resizeImageBilinear(const Image& src, int newW, int newH) {
    Image dst;
    dst.w = newW;
    dst.h = newH;
    dst.bgra.resize((size_t)newW * newH * 4);
    float xRatio = (float)src.w / newW;
    float yRatio = (float)src.h / newH;
    for (int y = 0; y < newH; ++y) {
        float sy = y * yRatio;
        int y0 = (int)sy;
        float dy = sy - y0;
        for (int x = 0; x < newW; ++x) {
            float sx = x * xRatio;
            int x0 = (int)sx;
            float dx = sx - x0;
            // Bilinear interpolation
            auto getPix = [&](int px, int py) -> const unsigned char* {
                px = std::clamp(px, 0, src.w - 1);
                py = std::clamp(py, 0, src.h - 1);
                return &src.bgra[(py * src.w + px) * 4];
            };
            const unsigned char* p00 = getPix(x0, y0);
            const unsigned char* p10 = getPix(x0 + 1, y0);
            const unsigned char* p01 = getPix(x0, y0 + 1);
            const unsigned char* p11 = getPix(x0 + 1, y0 + 1);
            for (int c = 0; c < 4; ++c) {
                float val =
                    p00[c] * (1 - dx) * (1 - dy) +
                    p10[c] * dx * (1 - dy) +
                    p01[c] * (1 - dx) * dy +
                    p11[c] * dx * dy;
                dst.bgra[(y * newW + x) * 4 + c] = (unsigned char)std::lround(val);
            }
        }
    }
    return dst;
}
