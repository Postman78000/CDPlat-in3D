#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <regex>
#include <string>
            std::string panelPath = "";
            if (!spec.image_off.empty()) {
                panelPath = "plugins/lcd_interface/ressources/" + spec.image_off;
            }
#include <chrono>
                Image panelImage;
                if (!panelPath.empty()) {
                    panelImage = PNGLoader::loadPNG(panelPath);
                } else {
                    // Create transparent background for cover_art or fallback
                    panelImage.w = spec.rect.w;
                    panelImage.h = spec.rect.h;
                    panelImage.bgra.resize(spec.rect.w * spec.rect.h * 4, 0);
                }
#include "debug.h"
#include "png_loader.h"
#include "framebuffer_linux.h"
#include "matrix_display.h"
#include "touchscreen_usb.h"
#include "simple_text_renderer.h"
#include "widget.h"
#include "cdplayer_thread.h"
#include "runtime_log.h"

// Global framebuffer instance
FramebufferLinux g_fb;
TouchscreenUSB g_touch;
bool g_running = true;
CDPlayerThread g_cdPlayer;

// Signal handler for clean shutdown
void signalHandler(int sig) {
    if (sig == SIGINT || sig == SIGTERM) {
        g_running = false;
        DEBUG_LOG("\nShutting down...");
        // Stop CD player thread if running
        if (g_cdPlayer.isRunning()) {
            g_cdPlayer.stop();
        }
    }
}

struct AppState {
    int width{0};
    int height{0};
    std::vector<unsigned char> framebuffer; // BGRA
    std::vector<std::unique_ptr<Widget>> widgets;  // All widgets (buttons + displays)
    Button* powerButton{nullptr};  // Quick access to power button
    MatrixTextDisplay* lcdTop{nullptr};      // Quick access to LCD panels
    EqualizerDisplay* lcdBottom{nullptr};
    Image background;
    Image reflectionOverlay;
    Image reflectionOverlayBottom;
    bool powerOffCountdownActive{false};
    int powerOffCountdownMs{0};
    bool needsRedraw{true}; // Dirty flag for rendering

    // Equalizer update throttling
    int eqUpdateCounter{0};
};

std::string readFileToString(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("Cannot open file: " + path.string());
    }
    std::ostringstream oss;
    oss << file.rdbuf();
    return oss.str();
}

struct WidgetSpec {
    std::string name;
    Widget::Rect rect;
    std::string image_on;
    std::string image_off;
};

std::vector<WidgetSpec> parseWidgets(const std::filesystem::path& jsonPath) {
    const std::string content = readFileToString(jsonPath);
    std::regex widgetRegex(
        R"(\{\s*\"name\"\s*:\s*\"([^\"]+)\"\s*,\s*\"top_left\"\s*:\s*\[\s*(\d+)\s*,\s*(\d+)\s*\]\s*,\s*\"bottom_right\"\s*:\s*\[\s*(\d+)\s*,\s*(\d+)\s*\]\s*,\s*\"image_on\"\s*:\s*\"([^\"]*)\"\s*,\s*\"image_off\"\s*:\s*\"([^\"]*)\"\s*\})");
    std::sregex_iterator it(content.begin(), content.end(), widgetRegex);
    std::sregex_iterator end;

    std::vector<WidgetSpec> widgets;
    for (; it != end; ++it) {
        WidgetSpec w;
        w.name = (*it)[1].str();
        int x1 = std::stoi((*it)[2].str());
        int y1 = std::stoi((*it)[3].str());
        int x2 = std::stoi((*it)[4].str());
        int y2 = std::stoi((*it)[5].str());
        w.rect.x = x1;
        w.rect.y = y1;
        w.rect.w = x2 - x1;
        w.rect.h = y2 - y1;
        w.image_on = (*it)[6].str();
        w.image_off = (*it)[7].str();
        widgets.push_back(w);
    }
    if (widgets.empty()) {
        throw std::runtime_error("No widgets found in " + jsonPath.string());
    }
    return widgets;
}

void handleTouchEvent(const TouchEvent& event, AppState& state) {
    if (event.type == TouchEvent::TOUCH_DOWN) {
        DEBUG_LOG("Touch at (" + std::to_string(event.x) + ", " + std::to_string(event.y) + ")");
        
        // Iterate through widgets and handle touch
        for (auto& widget : state.widgets) {
            if (widget->handleTouch(event.x, event.y)) {
                state.needsRedraw = true;
                DEBUG_LOG("Widget '" + widget->getName() + "' handled touch");
                break;  // Only one widget handles the touch
            }
        }
    }
}

void renderFrame(AppState& state) {
    // Copy background
    if (state.background.w == state.width && state.background.h == state.height) {
        state.framebuffer = state.background.bgra;
    } else {
        std::fill(state.framebuffer.begin(), state.framebuffer.end(), 0);
    }

    // Render all widgets (displays first, then buttons due to order in vector)
    for (auto& widget : state.widgets) {
        widget->render(state.framebuffer, state.width, state.height);
    }
    
    // Render reflection overlays
    if (state.lcdTop && state.reflectionOverlay.w > 0 && state.reflectionOverlay.h > 0) {
        DisplayWidget::alphaBlit(state.reflectionOverlay, state.lcdTop->getBounds(), 
                                   state.framebuffer, state.width, state.height);
    }
    if (state.lcdBottom && state.reflectionOverlayBottom.w > 0 && state.reflectionOverlayBottom.h > 0) {
        DisplayWidget::alphaBlit(state.reflectionOverlayBottom, state.lcdBottom->getBounds(),
                                   state.framebuffer, state.width, state.height);
    }
}

void initializeState(AppState& state) {
    try {
        // Load background from JSON
        std::ifstream resFile("plugins/lcd_interface/ressources/ressources.json");
        std::string resContent((std::istreambuf_iterator<char>(resFile)), std::istreambuf_iterator<char>());
        std::regex fondRegex(R"("fond_ecran"\s*:\s*\{[^}]*"width"\s*:\s*(\d+)[^}]*"height"\s*:\s*(\d+)[^}]*"image"\s*:\s*"([^"]+)"[^}]*\})");
        std::smatch fondMatch;
        int width = 0, height = 0;
        std::string fondImage;
        if (std::regex_search(resContent, fondMatch, fondRegex)) {
            width = std::stoi(fondMatch[1].str());
            height = std::stoi(fondMatch[2].str());
            fondImage = fondMatch[3].str();
        } else {
            throw std::runtime_error("fond_ecran not found in ressources.json");
        }
        std::string fondPath = "plugins/lcd_interface/ressources/" + fondImage;
        state.background = PNGLoader::loadPNG(fondPath);
        state.width = width;
        state.height = height;
        state.framebuffer.resize(state.width * state.height * 4);

        DEBUG_INFO("Application resolution: " << state.width << "x" << state.height);

        // Parse widget specifications
        auto displaySpecs = parseWidgets("ressources.json", "displays");
        auto buttonSpecs = parseWidgets("ressources.json", "buttons");

        // Create display panels first (render order: background -> displays -> buttons)
        for (const auto& spec : displaySpecs) {
            std::string panelPath;
            if (spec.name == "lcd_top") {
                panelPath = "plugins/lcd_interface/ressources/lcd_up_off.png";
            } else if (spec.name == "lcd_bottom") {
                panelPath = "plugins/lcd_interface/ressources/lcd_bottom_off.png";
            } else {
                runtime_log::warningf("Unknown display name: %s", spec.name.c_str());
                continue;
            }
            
            try {
                Image panelImage = PNGLoader::loadPNG(panelPath);
                
                if (spec.name == "lcd_top") {
                    auto panel = std::make_unique<MatrixTextDisplay>(spec.name, spec.rect, panelImage);
                    // Set initial text content
                    panel->setTopText("CD PLAYER");
                    panel->setBottomText("READY");
                    panel->setEnabled(false);  // Disabled until Power ON
                    state.lcdTop = panel.get();
                    state.widgets.push_back(std::move(panel));
                    // std::cout << "Created MatrixTextDisplay: " << spec.name << std::endl;
                } else if (spec.name == "lcd_bottom") {
                    auto panel = std::make_unique<EqualizerDisplay>(spec.name, spec.rect, panelImage);
                    // Initialize with default (random) levels, no audio stream by default
                    panel->setEnabled(false);  // Disabled until Power ON
                    state.lcdBottom = panel.get();
                    state.widgets.push_back(std::move(panel));
                    // std::cout << "Created EqualizerDisplay: " << spec.name << std::endl;
                } else {
                    runtime_log::warningf("Unknown display name: %s", spec.name.c_str());
                }
            } catch (const std::exception& e) {
                runtime_log::warningf("Could not load display panel %s: %s", panelPath.c_str(), e.what());
            }
        }

        // Create button widgets with power button callback
        auto powerButtonCallback = [&state](bool isOn) {
            DEBUG_LOG("Power button toggled to " << (isOn ? "ON" : "OFF"));
            
            if (!isOn) {
                // Power OFF: disable all other buttons (except power) and LCD displays
                DEBUG_LOG("Power OFF - disabling all other buttons");
                for (auto& widget : state.widgets) {
                    if (widget->getName() != "power") {
                        // Disable buttons but keep power always enabled
                        if (auto* btn = dynamic_cast<Button*>(widget.get())) {
                            btn->setEnabled(false);
                            btn->setState(false);  // Turn off visual state
                        }
                    }
                }
                // Disable LCD content display
                if (state.lcdTop) {
                    state.lcdTop->setEnabled(false);
                }
                if (state.lcdBottom) {
                    state.lcdBottom->setEnabled(false);
                }
                state.needsRedraw = true;
                state.powerOffCountdownActive = true;
                state.powerOffCountdownMs = 5000;
                DEBUG_LOG("Shutdown countdown started: 5 seconds");
                
                // Stop CD player thread when power goes OFF
                if (g_cdPlayer.isRunning()) {
                    g_cdPlayer.stop();
                }
            } else {
                // Power ON: enable other buttons and LCD displays
                DEBUG_LOG("Power ON - enabling all buttons");
                for (auto& widget : state.widgets) {
                    if (widget->getName() != "power") {
                        // Enable buttons
                        if (auto* btn = dynamic_cast<Button*>(widget.get())) {
                            btn->setEnabled(true);
                        }
                    }
                }
                // Enable LCD content display
                if (state.lcdTop) {
                    state.lcdTop->setEnabled(true);
                }
                if (state.lcdBottom) {
                    state.lcdBottom->setEnabled(true);
                }
                if (state.powerOffCountdownActive) {
                    state.powerOffCountdownActive = false;
                    state.powerOffCountdownMs = 0;
                    DEBUG_LOG("Shutdown countdown cancelled");
                }
                
                // Start CD player thread when power goes ON
                if (!g_cdPlayer.isRunning()) {
                    if (g_cdPlayer.start()) {
                        // Wait 500ms for thread to initialize, then send 'd' to initialize CD
                        std::thread([]{
                            std::this_thread::sleep_for(std::chrono::milliseconds(500));
                            g_cdPlayer.sendKeyEvent('d');
                        }).detach();
                    } else {
                        runtime_log::errorf("FAILED to start CD player");
                    }
                }
            }
        };

        for (const auto& spec : buttonSpecs) {
            std::string fileName = spec.name;
            std::replace(fileName.begin(), fileName.end(), '-', '_');
            
            std::string offPath = "plugins/lcd_interface/ressources/" + fileName + "_off.png";
            std::string onPath = "plugins/lcd_interface/ressources/" + fileName + "_on.png";
            
            try {
                Image offImage = PNGLoader::loadPNG(offPath);
                Image onImage = PNGLoader::loadPNG(onPath);
                
                if (spec.name == "power") {
                    // Create InteractiveButton for power with callback
                    auto powerBtn = std::make_unique<InteractiveButton>(
                        spec.name, spec.rect, onImage, offImage, '\0', true, powerButtonCallback);
                    state.powerButton = powerBtn.get();
                    state.powerButton->setEnabled(true);  // ALWAYS enabled
                    state.widgets.push_back(std::move(powerBtn));
                    DEBUG_INFO("Created InteractiveButton: " << spec.name);
                } else {
                    // Create InteractiveButton with keyboard mapping
                    char keyEvent = '\0';
                    bool isMomentary = false;
                    
                    if (spec.name == "play") {
                        keyEvent = 'p';
                        isMomentary = false;  // Play is toggle
                    } else if (spec.name == "previous") {
                        keyEvent = 'b';
                        isMomentary = true;   // Momentary button
                    } else if (spec.name == "next") {
                        keyEvent = 'n';
                        isMomentary = true;   // Momentary button
                    } else if (spec.name == "eject") {
                        keyEvent = 'e';
                        isMomentary = true;   // Momentary button
                    } else if (spec.name == "stop") {
                        keyEvent = 's';
                        isMomentary = true;   // Momentary button
                    }
                    
                    auto btn = std::make_unique<InteractiveButton>(
                        spec.name, spec.rect, onImage, offImage, keyEvent, false, nullptr, isMomentary);
                    btn->setEnabled(false);  // Start disabled (power is OFF)
                    state.widgets.push_back(std::move(btn));
                    DEBUG_INFO("Created InteractiveButton: " << spec.name);
                }
            } catch (const std::exception& e) {
                runtime_log::warningf("Could not load button images for %s: %s", spec.name.c_str(), e.what());
            }
        }

        // Load reflection overlays
        try {
            state.reflectionOverlay = PNGLoader::loadPNG("plugins/lcd_interface/ressources/reflet.png");
        } catch (...) {}

        try {
            state.reflectionOverlayBottom = PNGLoader::loadPNG("plugins/lcd_interface/ressources/reflet2.png");
        } catch (...) {}

        // std::cout << "State initialized successfully with " << state.widgets.size() << " widgets" << std::endl;
    } catch (const std::exception& e) {
        runtime_log::errorf("Fatal error during initialization: %s", e.what());
        throw;
    }
}

int main() {
    DEBUG_INFO("Interface LCD - Raspbian Framebuffer Edition");

    // Set up signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);

    try {
        // Initialize framebuffer
        DEBUG_LOG("Initializing framebuffer...");
        if (!g_fb.init("/dev/fb0")) {
            DEBUG_ERROR("Failed to initialize framebuffer");
            return 1;
        }
        // std::cout << "Framebuffer initialized: " << g_fb.width << "x" << g_fb.height << " @ " << g_fb.bpp << "bpp" << std::endl;

        // Initialize application state
        AppState state;
        initializeState(state);

        // Initialize touchscreen
        DEBUG_LOG("Initializing touchscreen...");
        if (g_touch.init()) {
            g_touch.setScreenDimensions(state.width, state.height);
            DEBUG_LOG("Touchscreen initialized successfully");
        } else {
            DEBUG_WARNING("Touchscreen not available, running in display-only mode");
        }

        // Render initial frame
        renderFrame(state);

        // Update framebuffer with initial content
        if (state.width == g_fb.width && state.height == g_fb.height) {
            g_fb.blit(state.framebuffer, state.width, state.height, 0, 0);
        } else {
            // std::cout << "Warning: Application resolution (" << state.width << "x" << state.height 
            //           << ") does not match framebuffer (" << g_fb.width << "x" << g_fb.height << ")" << std::endl;
            // Scale or crop as needed
            int w = std::min(state.width, g_fb.width);
            int h = std::min(state.height, g_fb.height);
            g_fb.blit(state.framebuffer, w, h, 0, 0);
        }

        // std::cout << "Application running. Press Ctrl+C to exit." << std::endl;

        // Main loop
        int frameCount = 0;
        bool processingTouchEvent = false;
        while (g_running) {
            // Animation frame - only if power is ON
            if (state.powerButton && state.powerButton->getState()) {
                // Update matrix text display animation
                if (state.lcdTop) {
                    state.lcdTop->updateAnimation(4);
                    state.lcdTop->setEnabled(true);
                }
                // Update equalizer display
                if (state.lcdBottom) {
                    state.lcdBottom->setEnabled(true);
                }
                state.needsRedraw = true; // Animations need redraw
            } else {
                // Power OFF: disable displays
                if (state.lcdTop) {
                    state.lcdTop->setEnabled(false);
                }
                if (state.lcdBottom) {
                    state.lcdBottom->setEnabled(false);
                }
            }
            frameCount++;

            // Update momentary buttons auto-off
            for (auto& widget : state.widgets) {
                if (auto* btn = dynamic_cast<InteractiveButton*>(widget.get())) {
                    if (btn->isMomentary() && btn->updateAutoOff()) {
                        state.needsRedraw = true;
                    }
                }
            }

            // Process touch events only if not already processing one
            if (g_touch.isOpen() && !processingTouchEvent) {
                TouchEvent touchEvent = g_touch.pollEvent();
                if (touchEvent.type == TouchEvent::TOUCH_DOWN) {
                    processingTouchEvent = true;
                    handleTouchEvent(touchEvent, state);
                    // Immediate redraw for touch events
                    renderFrame(state);
                    if (state.width == g_fb.width && state.height == g_fb.height) {
                        g_fb.blit(state.framebuffer, state.width, state.height, 0, 0);
                    }
                    state.needsRedraw = false;
                    // Clear any pending events before accepting new ones
                    while (g_touch.isOpen()) {
                        TouchEvent clearEvent = g_touch.pollEvent();
                        if (clearEvent.type == TouchEvent::NONE) break;
                    }
                    processingTouchEvent = false;
                }
            }

            // Handle power off countdown
            if (state.powerOffCountdownActive) {
                state.powerOffCountdownMs -= 33;  // Subtract frame time (33ms)
                if (state.powerOffCountdownMs <= 0) {
                    DEBUG_LOG("Shutdown countdown reached 0 - stopping application");
                    g_running = false;
                    break;
                }
                // Show countdown every second
                if (state.powerOffCountdownMs % 1000 < 33) {
                    DEBUG_LOG("Shutdown in " << (state.powerOffCountdownMs / 1000 + 1) << " seconds...");
                }
            }

            // Update equalizer levels only if power is ON (throttled to 25% of timer ticks)
            if (state.powerButton && state.powerButton->getState()) {
                state.eqUpdateCounter = (state.eqUpdateCounter + 1) % 4; // every 4th tick
                if (state.eqUpdateCounter == 0 && state.lcdBottom) {
                    // Simple random animation for equalizer
                    static std::random_device rd;
                    static std::mt19937 gen(rd());
                    static std::uniform_int_distribution<> levelDist(0, 12);
                    
                    std::array<int, 14> levels;
                    for (int i = 0; i < 14; ++i) {
                        levels[i] = levelDist(gen);
                    }
                    state.lcdBottom->setLevels(levels);
                    state.needsRedraw = true;
                }
            }

            // Update rendering only when needed (dirty flag)
            if (state.needsRedraw) {
                renderFrame(state);
                if (state.width == g_fb.width && state.height == g_fb.height) {
                    g_fb.blit(state.framebuffer, state.width, state.height, 0, 0);
                }
                state.needsRedraw = false;
            }

            usleep(33000); // 33ms per frame (~30 FPS)
        }

        DEBUG_INFO("Cleaning up...");
        g_touch.close();
        g_fb.clear();
        g_fb.close();

    } catch (const std::exception& e) {
        runtime_log::errorf("Fatal error: %s", e.what());
        g_fb.close();
        return 1;
    }

    return 0;
}
