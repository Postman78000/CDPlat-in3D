#include "../../core/plugin_interface.h"
#include "../../core/spectrum_lcd_adapter.h"
#include "display_backend.h"
#include "mouse_input_v2.h"
#include "touchscreen_usb.h"
#include "png_loader.h"
#include "ressource_loader.h"
#include "widget.h"
#include "debug.h"
#include "../../src/runtime_log.h"

#include <memory>
#include <vector>
#include <deque>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <array>
#include <thread>
#include <map>
#include <unordered_set>
#include <atomic>
#include <mutex>
#include <cstring>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/select.h>
#include <curl/curl.h>
#include <jpeglib.h>
#include <setjmp.h>
#include <cstdlib>
#include <cctype>
#include <unistd.h>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace {
constexpr char kBtCmdToggleDefault = 'T';
constexpr char kBtCmdScanInputDefault = 'I';
constexpr char kBtCmdScanOutputDefault = 'O';
constexpr char kBtCmdCancelSelectionDefault = 'X';
constexpr char kBtCmdSelectBaseDefault = 'A';
constexpr char kBtCmdInputPinSubmitDefault = 'P';
constexpr int kBtCmdMaxSelectableDefault = 26;
constexpr int kBtPopupWaitingTimeoutMs = 30000;
constexpr float kBtInputBlinkIntervalSeconds = 0.45f;
constexpr const char* kBluetoothInputPinFile = "/.cache/cdplayer/input_pairing_pin.txt";
constexpr int kIrLearningStageRequired = 0;
constexpr int kIrLearningStageStep = 1;
constexpr int kIrLearningStageCompleted = 2;
constexpr int kIrLearningStageFailed = 3;
constexpr int kIrLearningStageCancelled = 4;
}

bool isRuntimeVerbose() {
    const char* value = std::getenv("INTERFACE_LCD_VERBOSE");
    return value && value[0] != '\0' && std::strcmp(value, "0") != 0;
}

class LCDPluginBase : public IInterfacePlugin {
public:
    static bool fileExists(const std::string& path) {
        struct stat st;
        return stat(path.c_str(), &st) == 0;
    }

    std::string getResourcePath() const {
        const std::vector<std::string> candidates = {
            "./plugins/player_champagne",
            "../plugins/player_champagne",
            "./plugins",
            "../plugins",
            "/usr/local/lib/interface_lcd/plugins/player_champagne"
        };

        for (const auto& candidate : candidates) {
            if (fileExists(candidate + "/ressources.bin")) {
                return candidate;
            }
        }

        return std::string();
    }

protected:

    struct WidgetData {
        std::string name;
        Widget::Rect rect;
        std::string image_on;
        std::string image_off;
        float zoom_factor{1.0f};
        int columns{14};
        int rectangles{12};
        bool stereo{false};
        int display_width{0};
        int display_height{0};
    };

    struct FondEcranData {
        int width{0};
        int height{0};
        int display_width{0};
        int display_height{0};
        std::string image;
        float zoom_factor{1.0f};
    };

    LCDPluginBase() : running_(true) {}
    virtual ~LCDPluginBase() override {}

    // Parse ressources.json and fill widgets, fond_ecran, etc.
    bool loadRessources() {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            runtime_log::errorf("Failed to load ressources.json from bundle");
            return false;
        }

        try {
            json j = json::parse(content);
            
            // Parse fond_ecran
            if (j.contains("fond_ecran")) {
                const auto& fond = j["fond_ecran"];
                fond_ecran_.width = fond.value("width", 1024);
                fond_ecran_.height = fond.value("height", 600);
                fond_ecran_.display_width = fond.value("display_width", fond_ecran_.width);
                fond_ecran_.display_height = fond.value("display_height", fond_ecran_.height);
                fond_ecran_.image = fond.value("image", "");
                fond_ecran_.zoom_factor = 1.0f;
            }

            // Parse buttons
            widgetSpecs_.clear();
            if (j.contains("buttons") && j["buttons"].is_array()) {
                for (const auto& btn : j["buttons"]) {
                    WidgetData w;
                    w.name = btn.value("name", "");
                    if (btn.contains("top_left") && btn["top_left"].is_array() && btn["top_left"].size() >= 2) {
                        w.rect.x = btn["top_left"][0];
                        w.rect.y = btn["top_left"][1];
                    }
                    w.image_on = btn.value("image_on", "");
                    w.image_off = btn.value("image_off", "");
                    w.display_width = btn.value("display_width", 0);
                    w.display_height = btn.value("display_height", 0);
                    w.rect.w = w.display_width;
                    w.rect.h = w.display_height;
                    w.zoom_factor = 1.0f;
                    w.columns = btn.value("columns", 14);
                    w.rectangles = btn.value("rectangles", 12);
                    w.stereo = btn.value("stereo", false);
                    widgetSpecs_.push_back(w);
                }
            }
            
            // Parse cover_art from displays
            if (j.contains("displays") && j["displays"].is_array()) {
                for (const auto& disp : j["displays"]) {
                    if (disp.value("name", "") == "cover_art") {
                        WidgetData w;
                        w.name = "cover_art";
                        if (disp.contains("top_left") && disp["top_left"].is_array() && disp["top_left"].size() >= 2) {
                            w.rect.x = disp["top_left"][0];
                            w.rect.y = disp["top_left"][1];
                        }
                        w.display_width = disp.value("display_width", 0);
                        w.display_height = disp.value("display_height", 0);
                        w.rect.w = w.display_width;
                        w.rect.h = w.display_height;
                        w.zoom_factor = 1.0f;
                        widgetSpecs_.push_back(w);
                    }
                }
            }
            
        } catch (const json::exception& e) {
            return false;
        }
        
        return true;
    }

    // Load and display background
    bool loadBackground() {
        try {
            std::vector<uint8_t> imageData = ResourceLoader::getFile("ressources/" + fond_ecran_.image);
            if (imageData.empty()) {
                return false;
            }
            background_ = PNGLoader::loadPNGFromMemory(imageData, fond_ecran_.image);
            const int targetW = fond_ecran_.display_width > 0 ? fond_ecran_.display_width : fond_ecran_.width;
            const int targetH = fond_ecran_.display_height > 0 ? fond_ecran_.display_height : fond_ecran_.height;
            if (targetW > 0 && targetH > 0 && (background_.w != targetW || background_.h != targetH)) {
                background_ = resizeImage(background_, targetW, targetH);
            }
            if (fond_ecran_.zoom_factor != 1.0f) {
                background_ = applyZoom(background_, fond_ecran_.zoom_factor);
            }
            return true;
        } catch (...) {
            return false;
        }
    }

    static Image applyZoom(const Image& src, float zoom) {
        if (zoom <= 0.0f || zoom == 1.0f || src.w <= 0 || src.h <= 0) {
            return src;
        }
        Image dst;
        dst.w = static_cast<int>(src.w * zoom);
        dst.h = static_cast<int>(src.h * zoom);
        if (dst.w <= 0 || dst.h <= 0) {
            return src;
        }
        dst.bgra.resize(dst.w * dst.h * 4);
        for (int y = 0; y < dst.h; ++y) {
            int srcY = std::min(static_cast<int>(y / zoom), src.h - 1);
            for (int x = 0; x < dst.w; ++x) {
                int srcX = std::min(static_cast<int>(x / zoom), src.w - 1);
                const int srcIdx = (srcY * src.w + srcX) * 4;
                const int dstIdx = (y * dst.w + x) * 4;
                dst.bgra[dstIdx + 0] = src.bgra[srcIdx + 0];
                dst.bgra[dstIdx + 1] = src.bgra[srcIdx + 1];
                dst.bgra[dstIdx + 2] = src.bgra[srcIdx + 2];
                dst.bgra[dstIdx + 3] = src.bgra[srcIdx + 3];
            }
        }
        return dst;
    }

    static Image resizeImage(const Image& src, int newW, int newH) {
        if (newW <= 0 || newH <= 0 || (src.w == newW && src.h == newH)) {
            return src;
        }
        Image dst;
        dst.w = newW;
        dst.h = newH;
        dst.bgra.resize(static_cast<size_t>(newW) * newH * 4, 0);
        const float scaleX = static_cast<float>(src.w) / static_cast<float>(newW);
        const float scaleY = static_cast<float>(src.h) / static_cast<float>(newH);
        for (int y = 0; y < newH; ++y) {
            int srcY = std::min(static_cast<int>(y * scaleY), src.h - 1);
            for (int x = 0; x < newW; ++x) {
                int srcX = std::min(static_cast<int>(x * scaleX), src.w - 1);
                const int srcIdx = (srcY * src.w + srcX) * 4;
                const int dstIdx = (y * newW + x) * 4;
                dst.bgra[dstIdx + 0] = src.bgra[srcIdx + 0];
                dst.bgra[dstIdx + 1] = src.bgra[srcIdx + 1];
                dst.bgra[dstIdx + 2] = src.bgra[srcIdx + 2];
                dst.bgra[dstIdx + 3] = src.bgra[srcIdx + 3];
            }
        }
        return dst;
    }

    // Render background to framebuffer
    void renderBackground(std::vector<unsigned char>& framebuffer, int width, int height, int offsetX = 0, int offsetY = 0) {
        // Fill entire framebuffer with black
        framebuffer.assign(width * height * 4, 0);
        
        // If we have an offset (screen larger than CD player), blit background at offset position
        if (offsetX > 0 || offsetY > 0) {
            const int stride = width * 4;
            for (int y = 0; y < background_.h && (y + offsetY) < height; ++y) {
                if (y + offsetY < 0) continue;
                const unsigned char* src = &background_.bgra[static_cast<size_t>(y) * background_.w * 4];
                unsigned char* dst = &framebuffer[static_cast<size_t>(y + offsetY) * stride + offsetX * 4];
                int copyWidth = std::min(background_.w, width - offsetX);
                std::memcpy(dst, src, static_cast<size_t>(copyWidth) * 4);
            }
        } else {
            // No offset - direct copy or resize
            if (background_.w == width && background_.h == height) {
                framebuffer = background_.bgra;
            } else {
                const int stride = width * 4;
                const int copyW = std::min(background_.w, width);
                const int copyH = std::min(background_.h, height);
                for (int y = 0; y < copyH; ++y) {
                    const unsigned char* src = &background_.bgra[static_cast<size_t>(y) * background_.w * 4];
                    unsigned char* dst = &framebuffer[static_cast<size_t>(y) * stride];
                    std::memcpy(dst, src, static_cast<size_t>(copyW) * 4);
                }
            }
        }
    }

    // Refresh the framebuffer (background + widgets)
    virtual void refresh() {
        renderBackground(framebuffer_, fond_ecran_.width, fond_ecran_.height);
        // Les widgets sont rendus par la classe dérivée
        // TODO: push framebuffer to hardware
    }

    // CD info retrieval (stub)
    void fetchCDInfo() {
        // TODO: implement discid/musicbrainzid extraction
        // TODO: call fetchMusicBrainzData()
    }

    // MusicBrainz API fetch (stub)
    void fetchMusicBrainzData(const std::string& discid) {
        (void)discid;
        // TODO: implement HTTP request to MusicBrainz API
        // Fill artist_, album_, albumDuration_, trackTitles_, trackDurations_
    }

    // Helper: Callback for curl download
    static size_t curlWriteCallback(void* contents, size_t size, size_t nmemb, void* userp) {
        ((std::string*)userp)->append((char*)contents, size * nmemb);
        return size * nmemb;
    }

    // Helper: Download file from URL
    bool downloadFile(const std::string& url, std::vector<unsigned char>& outBuffer) {
        CURL* curl = curl_easy_init();
        if (!curl) return false;

        std::string readBuffer;
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curlWriteCallback);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &readBuffer);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

        CURLcode res = curl_easy_perform(curl);
        curl_easy_cleanup(curl);

        if (res == CURLE_OK && !readBuffer.empty()) {
            outBuffer.assign(readBuffer.begin(), readBuffer.end());
            return true;
        }
        return false;
    }

    // Get cache directory path in the user's home
    std::string getCacheDirectory() const {
        const char* home = getenv("HOME");
        if (!home || home[0] == '\0') {
            home = "/tmp";
        }

        const std::string cacheParent = std::string(home) + "/.cache";
        const std::string cacheDir = cacheParent + "/interface-lcd";
        struct stat st = {};
        if (stat(cacheParent.c_str(), &st) != 0) {
            mkdir(cacheParent.c_str(), 0755);
        }
        if (stat(cacheDir.c_str(), &st) != 0) {
            mkdir(cacheDir.c_str(), 0755);
        }
        return cacheDir;
    }

    // Get cache file path for cover art based on MBID
    std::string getCoverCachePath(const std::string& mbid) const {
        return getCacheDirectory() + "/cover_" + mbid + ".png";
    }

    // Download cover art from coverartarchive.org and cache it
    // Helper: Detect image format from magic bytes
    static std::string detectImageFormat(const std::vector<unsigned char>& data) {
        if (data.size() < 4) return ".img";
        
        // Check PNG magic bytes: 89 50 4E 47
        if (data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47) {
            return ".png";
        }
        
        // Check JPEG magic bytes: FF D8 FF
        if (data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
            return ".jpg";
        }
        
        // Check WebP magic bytes: RIFF ... WEBP
        if (data.size() >= 12 && data[0] == 0x52 && data[1] == 0x49 && 
            data[2] == 0x46 && data[3] == 0x46 &&
            data[8] == 0x57 && data[9] == 0x45 && data[10] == 0x42 && data[11] == 0x50) {
            return ".webp";
        }
        
        return ".img";
    }

    bool downloadAndCacheCover(const std::string& mbid, std::string& outPath) {
        if (mbid.empty()) return false;

        std::string baseCachePath = getCacheDirectory() + "/cover_" + mbid;
        
        // Check if already cached (any format)
        for (const auto& ext : {".png", ".jpg", ".webp", ".img"}) {
            std::string cachePath = baseCachePath + std::string(ext);
            std::ifstream cachedFile(cachePath, std::ios::binary);
            if (cachedFile.good()) {
                outPath = cachePath;
                return true;
            }
        }

        // Download from coverartarchive.org (will receive PNG or JPEG)
        // Try to get PNG first, fallback to any available format
        std::vector<std::string> urls = {
            "https://coverartarchive.org/release/" + mbid + "/front.png",
            "https://coverartarchive.org/release/" + mbid + "/front.jpg",
            "https://coverartarchive.org/release/" + mbid + "/front"
        };
        
        std::vector<unsigned char> imageData;
        std::string successUrl;
        for (const auto& url : urls) {
            imageData.clear();
            if (downloadFile(url, imageData) && !imageData.empty()) {
                successUrl = url;
                break;
            }
        }
        
        if (imageData.empty()) {
            return false;
        }

        // Detect image format and use appropriate extension
        std::string ext = detectImageFormat(imageData);
        std::string cachePath = baseCachePath + ext;

        // Save to cache with correct extension
        std::ofstream cacheFile(cachePath, std::ios::binary);
        if (!cacheFile.write(reinterpret_cast<char*>(imageData.data()), imageData.size())) {
            return false;
        }
        cacheFile.close();
        
        cacheFile.close();

        outPath = cachePath;
        return true;
    }

    // Expose data for widgets
    const std::string& getArtist() const { return artist_; }
    const std::string& getAlbum() const { return album_; }
    int getAlbumDuration() const { return albumDuration_; }
    const std::vector<std::string>& getTrackTitles() const { return trackTitles_; }
    const std::vector<int>& getTrackDurations() const { return trackDurations_; }
    const std::string& getDiscId() const { return discid_; }
    const std::string& getMusicBrainzId() const { return musicbrainzid_; }
    std::string getCacheDir() const { return getCacheDirectory(); }
    float getZoomFactor(const std::string& widgetName) const {
        if (widgetName == "fond_ecran") return fond_ecran_.zoom_factor;
        for (const auto& w : widgetSpecs_) if (w.name == widgetName) return w.zoom_factor;
        return 1.0f;
    }

    const WidgetData* findWidgetSpec(const std::string& widgetName) const {
        for (const auto& w : widgetSpecs_) {
            if (w.name == widgetName) return &w;
        }
        return nullptr;
    }

    FondEcranData fond_ecran_;
    std::vector<WidgetData> widgetSpecs_;
    Image background_;
    std::vector<unsigned char> framebuffer_;
    std::string artist_, album_, discid_, musicbrainzid_, releaseId_;
    int albumDuration_ = 0;
    std::vector<std::string> trackTitles_;
    std::vector<int> trackDurations_;
    bool running_;
};

class LCDInterfacePlugin : public LCDPluginBase {
public:
        LCDInterfacePlugin()
                : LCDPluginBase(),
                    engine_(nullptr),
                    forceMouse_(false),
                    useMouse_(false),
                    mouseDown_(false),
                    mouseX_(0),
                    mouseY_(0),
                    width_(0),
                    height_(0),
                    powerButton_(nullptr),
                    playButton_(nullptr),
                    bluetoothButton_(nullptr),
                    bluetoothPopup_(nullptr),
                    bluetoothPinPopup_(nullptr),
                    irLearningPopup_(nullptr),
                    lcdTop_(nullptr),
                    lcdBottom_(nullptr),
                    coverArtDisplay_(nullptr),
                    refletLcd_(nullptr),
                    powerOffCountdownActive_(false),
                    powerOffCountdownMs_(0),
                    eqUpdateCounter_(0),
                    cdTrackCount_(0),
                    currentTrack_(0) {}
    
    ~LCDInterfacePlugin() override {
        shutdown();
    }
    
    bool initialize(IPlayerEngine* engine) override {
        // Log pour vérifier que initialize est appelée
        FILE* log = fopen("/tmp/plugin_initialize_called.log", "w");
        if (log) {
            fprintf(log, "PLUGIN INITIALIZE CALLED\n");
            fflush(log);
            fclose(log);
        }
        
        engine_ = engine;
        
        // Initialize framebuffer
        const int preferredWidth = fond_ecran_.display_width > 0 ? fond_ecran_.display_width : fond_ecran_.width;
        const int preferredHeight = fond_ecran_.display_height > 0 ? fond_ecran_.display_height : fond_ecran_.height;

        if (!fb_.init(preferredWidth, preferredHeight)) {
            runtime_log::errorf("Failed to initialize display backend");
            return false;
        }

        const std::string resourcePath = getResourcePath();
        if (resourcePath.empty()) {
            runtime_log::errorf("ressources.bin not found");
            return false;
        }

        std::string bundlePath = resourcePath + "/ressources.bin";
        if (!ResourceLoader::loadBundle(bundlePath)) {
            runtime_log::errorf("Failed to load bundle: %s", bundlePath.c_str());
            return false;
        }
        
        // Load ressources.json
        if (!loadRessources()) {
            runtime_log::errorf("Failed to load ressources.json");
            return false;
        }

        loadBluetoothCommandsFromJson();

        width_ = fond_ecran_.width > 0 ? fond_ecran_.width : fb_.width;
        height_ = fond_ecran_.height > 0 ? fond_ecran_.height : fb_.height;
        
        // Center CD player if screen is larger than 1024x600
        const int cdPlayerWidth = 1024;
        const int cdPlayerHeight = 600;
        if (fb_.width > cdPlayerWidth) {
            offset_x_ = (fb_.width - cdPlayerWidth) / 2;
        }
        if (fb_.height > cdPlayerHeight) {
            offset_y_ = (fb_.height - cdPlayerHeight) / 2;
        }
        
        // Framebuffer size = actual screen size (may be larger than CD player)
        framebuffer_.resize(fb_.width * fb_.height * 4);
        
        // Load background from JSON
        if (!loadBackground()) {
            runtime_log::errorf("Failed to load background");
            return false;
        }
        renderBackground(framebuffer_, fb_.width, fb_.height, offset_x_, offset_y_);
        
        // Load widget specs
        auto allSpecs = parseWidgets();
        auto imageSpecs = parseImageWidgets();
        std::vector<WidgetSpec> displaySpecs;
        std::vector<WidgetSpec> buttonSpecs;
        const std::unordered_set<std::string> displayNames = {"lcd_top", "lcd_bottom", "cover_art", "reflet_lcd"};
        for (const auto& spec : allSpecs) {
            if (displayNames.count(spec.name) > 0) {
                displaySpecs.push_back(spec);
            } else {
                buttonSpecs.push_back(spec);
            }
        }

        // Create static images (e.g. lcd_fond)
        createImageWidgets(imageSpecs);
        
        // Create displays
        createDisplays(displaySpecs);
        
        // Sauvegarder les zones de fond sous lcd_top et lcd_bottom
        saveLcdBackgrounds();
        
        // Create buttons
        createButtons(buttonSpecs);
        syncCoverVisibilityWithPower();
        
        const char* forceMouseEnv = std::getenv("INTERFACE_LCD_FORCE_MOUSE");
        forceMouse_ = (forceMouseEnv && forceMouseEnv[0] != '\0');

        FILE* initLog = fopen("/tmp/plugin_init.log", "w");
        if (initLog) {
            fprintf(initLog, "[INIT] About to initialize mouse\n");
            fflush(initLog);
            fclose(initLog);
        }

        // Input selection: touchscreen by default, mouse only when forced or fallback
        useMouse_ = false;
        if (forceMouse_) {
            useMouse_ = initMouse();
        } else {
            if (!touch_.init()) {
                if (isRuntimeVerbose()) {
                    runtime_log::verbosef(true, "Warning: Could not open touchscreen, fallback to mouse\n");
                }
                useMouse_ = initMouse();
            } else {
                const int areaW = (width_ > 0) ? width_ : fb_.width;
                const int areaH = (height_ > 0) ? height_ : fb_.height;
                touch_.setScreenDimensions(areaW, areaH);
                useMouse_ = false;
            }
        }
        
        // Setup player event callback
        engine_->setEventCallback([this](const PlayerEvent& event) {
            enqueuePlayerEvent(event);
        });
        
        // Connecter l'adaptateur spectre au widget égaliseur pour la lecture
        // Créer notre propre adaptateur avec les paramètres du JSON (stereo ou mono)
        if (lcdBottom_ && engine_) {
            // eqStereo_ est défini lors de la création du widget lcd_bottom
            bool stereo_mode = eqStereo_;
            spectrum_adapter_ = std::make_shared<SpectrumLCDAdapter>(
                static_cast<size_t>(eqColumns_), 
                stereo_mode,  // Mode stéréo selon config JSON
                5,            // Smoothing
                eqRectangles_ // Max level
            );
            
            if (spectrum_adapter_) {
                lcdBottom_->setAudioStream(spectrum_adapter_);
                
                // Demander au PlayerEngine de connecter notre adaptateur au AudioPlayer
                engine_->setSpectrumAdapter(spectrum_adapter_.get());
            }
        }
        
        // Create Bluetooth popup window (initially hidden)
        Widget::Rect popupRect = getPopupRectFromJson("bluetooth_popup", Widget::Rect{200, 100, 624, 400});
        auto popup = std::make_unique<BluetoothPopupWindow>("bluetooth_popup", popupRect);
        popup->setLayer(getPopupLayerFromJson("bluetooth_popup", 10));
        popup->setVisible(false);
        popup->setDrawSeparators(false);
        try {
            std::string popupImageName = getPopupImageFromJson("bluetooth_popup");
            if (popupImageName.empty()) {
                popupImageName = "bluetooth_popup.png";
            }
            Image popupImage = loadPNGFromBundle(popupImageName);
            if (popupImage.w != popupRect.w || popupImage.h != popupRect.h) {
                popupImage = resizeImage(popupImage, popupRect.w, popupRect.h);
            }
            popup->setBackgroundImage(popupImage);
        } catch (const std::exception& e) {
            if (isRuntimeVerbose()) {
                runtime_log::verbosef(true, "Warning: Could not load bluetooth popup image: %s\n", e.what());
            }
        }
        {
            const auto [messageLines, messageZoom] = getPopupMessageLayoutFromJson("bluetooth_popup");
            if (!messageLines.empty()) {
                popup->setMessageLayout(messageLines, messageZoom);
            }
        }
        popup->setDeviceSelectCallback([this](int deviceIndex) {
            handleBluetoothDeviceSelection(deviceIndex);
        });
        bluetoothPopup_ = popup.get();
        widgets_.push_back(std::move(popup));

        Widget::Rect pinPopupRect = getPopupRectFromJson("bluetooth_popup", Widget::Rect{200, 100, 624, 400});
        auto pinPopup = std::make_unique<BluetoothPinPopupWindow>("bluetooth_pin_popup", pinPopupRect);
        pinPopup->setLayer(getPopupLayerFromJson("bluetooth_popup", 11));
        pinPopup->setVisible(false);
        pinPopup->setSubmitCallback([this](const std::string& pinCode) {
            handleBluetoothInputPinSubmitted(pinCode);
        });
        bluetoothPinPopup_ = pinPopup.get();
        widgets_.push_back(std::move(pinPopup));

        Widget::Rect irPopupRect = getPopupRectFromJson("ir_learning_popup", Widget::Rect{192, 90, 640, 420});
        if (fb_.width > 0 && fb_.height > 0) {
            irPopupRect.w = std::min(irPopupRect.w, fb_.width);
            irPopupRect.h = std::min(irPopupRect.h, fb_.height);
            irPopupRect.x = std::clamp(irPopupRect.x, 0, std::max(0, fb_.width - irPopupRect.w));
            irPopupRect.y = std::clamp(irPopupRect.y, 0, std::max(0, fb_.height - irPopupRect.h));
        }
        auto irPopup = std::make_unique<IRLearningPopupWindow>("ir_learning_popup", irPopupRect);
        irPopup->setLayer(getPopupLayerFromJson("ir_learning_popup", 12));
        irPopup->setVisible(false);
        irPopup->setActions([this]() {
            if (engine_) {
                engine_->commitIrLearning();
            }
            if (irLearningPopup_) {
                irLearningPopup_->setVisible(false);
            }
        }, [this]() {
            if (engine_) {
                engine_->cancelIrLearning();
            }
            if (irLearningPopup_) {
                irLearningPopup_->setVisible(false);
            }
        });
        irLearningPopup_ = irPopup.get();
        widgets_.push_back(std::move(irPopup));
        
        // Initial render
        render();
        
        return true;
    }
    
    void shutdown() override {
        running_ = false;
        if (fb_.isValid()) {
            fb_.clear();
            fb_.update();
        }
        widgets_.clear();
        shutdownMouse();
    }
    
    void update(float deltaTime) override {
        char debugKey = '\0';
        while (pollDebugKey(debugKey)) {
            if (debugKey == 17) { // Ctrl+Q
                running_ = false;
                break;
            }
            if (debugKey == 'l' || debugKey == 'L') {
                debugLcdHidden_ = !debugLcdHidden_;
                if (debugLcdHidden_) {
                    hideLcdForPopup();
                } else {
                    if (lcdTop_) lcdTop_->setVisible(true);
                    if (lcdBottom_) lcdBottom_->setVisible(true);
                    syncCoverVisibilityWithPower();
                    if (refletLcd_) refletLcd_->setVisible(true);
                    lcdHiddenForPopup_ = false;
                }
                render();
            } else if (debugKey == 'm' || debugKey == 'M') {
                if (bluetoothPopup_) {
                    if (!bluetoothPopup_->isVisible()) {
                        hideLcdForPopup();
                        bluetoothPopup_->showLoading();
                    } else {
                        bluetoothPopup_->setVisible(false);
                    }
                    render();
                }
            } else if (debugKey == 'r' || debugKey == 'R') {
                if (engine_) {
                    engine_->startIrLearning();
                }
            }
        }
        if (useMouse_) {
            // Consommer les événements de la queue (traités par callback)
            if (mouseInput_) {
                MouseEvent event;
                while (mouseInput_->pollEvent(event)) {
                    // Les événements sont déjà traités par le callback
                }
            }
        } else {
            // Handle touchscreen events
            TouchEvent te = touch_.pollEvent();
            while (te.type != TouchEvent::NONE) {
                TouchEvent mouseCoordsEvent = convertTouchToMouseCoordinates(te);
                handleTouch(mouseCoordsEvent);
                te = touch_.pollEvent();
            }
        }

        processPendingPlayerEvents();
        
        // Check for long-press detection on all interactive buttons
        bool needsRedraw = false;
        for (auto& widget : widgets_) {
            if (auto* btn = dynamic_cast<InteractiveButtonWithBase*>(widget.get())) {
                if (btn->checkLongPress()) {
                    needsRedraw = true;
                }
                
                if (btn->updateAutoOff()) {
                    needsRedraw = true;
                }
            }
        }

        if (bluetoothInputListening_) {
            const auto now = std::chrono::steady_clock::now();
            if (bluetoothInputListenDeadline_.time_since_epoch().count() > 0 &&
                now >= bluetoothInputListenDeadline_) {
                stopBluetoothInputListening();
                const bool keepOn = bluetoothAnyDeviceConnected_ || preferredOutputConnectionSucceeded_;
                if (bluetoothButton_) {
                    bluetoothButton_->setState(keepOn);
                }
                bluetoothWasOn_ = keepOn;
                needsRedraw = true;
            } else {
                bluetoothBlinkElapsed_ += deltaTime;
                if (bluetoothBlinkElapsed_ >= kBtInputBlinkIntervalSeconds) {
                    bluetoothBlinkElapsed_ = 0.0f;
                    bluetoothBlinkStateOn_ = !bluetoothBlinkStateOn_;
                    if (bluetoothButton_) {
                        bluetoothButton_->setState(bluetoothBlinkStateOn_);
                    }
                    needsRedraw = true;
                }
            }
        }

        if (bluetoothPopup_ && bluetoothPopup_->updateClose()) {
            needsRedraw = true;
        }

        if (bluetoothPopup_ && bluetoothPopup_->isWaitingForList()) {
            if (bluetoothPopup_->updateAnimation()) {
                needsRedraw = true;
            }
            if (bluetoothPopup_->updateWaitingTimeout(kBtPopupWaitingTimeoutMs)) {
                if (bluetoothInputListening_) {
                    applyBluetoothButtonStateAfterInputFailure();
                }
                needsRedraw = true;
            }
        }

        // Process pending bluetooth events from engine thread (thread-safe)
        if (bluetoothDeviceListPending_.exchange(false)) {
            if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
                std::vector<BluetoothPopupWindow::BluetoothDeviceItem> items;
                {
                    std::lock_guard<std::mutex> lock(bluetoothDevicesMutex_);
                    items = pendingBluetoothDevices_;
                }
                if (isRuntimeVerbose()) {
                    runtime_log::verbosef(true, "[LCDInterfacePlugin] bluetooth_popup list received: %zu appareil(s)\n", items.size());
                    for (size_t index = 0; index < items.size(); ++index) {
                        const auto& item = items[index];
                        runtime_log::verbosef(true,
                                              "[LCDInterfacePlugin]   [POPUP][%zu] name='%s' addr=%s paired=%s connected=%s\n",
                                              index,
                                              item.name.empty() ? "<sans-nom>" : item.name.c_str(),
                                              item.address.c_str(),
                                              item.paired ? "yes" : "no",
                                              item.connected ? "yes" : "no");
                    }
                }
                bluetoothPopup_->setPreferredDeviceAddress(readPreferredBluetoothDevice());
                // In input listening mode, offer IR learning as an alternative
                if (bluetoothInputListening_) {
                    BluetoothPopupWindow::BluetoothDeviceItem irItem;
                    irItem.name = "Nouvelle telecommande (IR)";
                    irItem.address = "__ir_learning__";
                    irItem.paired = false;
                    irItem.connected = false;
                    items.push_back(irItem);
                }
                bluetoothPopup_->showDeviceList(items);
                bluetoothPopup_->setVisible(true);
                hideLcdForPopup();
            }
            needsRedraw = true;
        }
        if (bluetoothConnectedPending_.exchange(false)) {
            // Device connected - close popup, keep button ON
            if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
                bluetoothPopup_->setVisible(false);
            }
            if (bluetoothPinPopup_ && bluetoothPinPopup_->isVisible()) {
                bluetoothPinPopup_->hide();
            }
            const std::string preferredOutputAddress = readPreferredBluetoothDevice();
            if (!preferredOutputAddress.empty() &&
                pendingBluetoothConnectedAddress_ == preferredOutputAddress) {
                preferredOutputConnectionSucceeded_ = true;
            }
            stopBluetoothInputListening();
            bluetoothAnyDeviceConnected_ = true;
            if (bluetoothButton_) {
                bluetoothButton_->setState(true);
                bluetoothWasOn_ = true;
            }
            needsRedraw = true;
        }
        if (bluetoothDisconnectedPending_.exchange(false)) {
            // Device disconnected - close popup, set button state
            if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
                bluetoothPopup_->setVisible(false);
            }
            if (bluetoothPinPopup_ && bluetoothPinPopup_->isVisible()) {
                bluetoothPinPopup_->hide();
            }
            bluetoothAnyDeviceConnected_ = false;

            if (bluetoothInputListening_) {
                applyBluetoothButtonStateAfterInputFailure();
            } else if (bluetoothButton_) {
                bluetoothButton_->setState(false);
                bluetoothWasOn_ = false;
            }
            needsRedraw = true;
        }
        if (bluetoothConnectFailedPending_.exchange(false)) {
            if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
                bluetoothPopup_->setVisible(false);
            }
            if (bluetoothPinPopup_ && bluetoothPinPopup_->isVisible()) {
                bluetoothPinPopup_->hide();
            }
            if (bluetoothInputListening_) {
                applyBluetoothButtonStateAfterInputFailure();
            } else if (bluetoothButton_) {
                bluetoothButton_->setState(false);
                bluetoothWasOn_ = false;
            }
            needsRedraw = true;
        }

        const bool bluetoothListPopupVisible = bluetoothPopup_ && bluetoothPopup_->isVisible();
        const bool bluetoothPinPopupVisible = bluetoothPinPopup_ && bluetoothPinPopup_->isVisible();
        const bool irLearningPopupVisible = irLearningPopup_ && irLearningPopup_->isVisible();
        if (lcdHiddenForPopup_ && !bluetoothListPopupVisible && !bluetoothPinPopupVisible && !irLearningPopupVisible) {
            if (lcdTop_) lcdTop_->setVisible(true);
            if (lcdBottom_) lcdBottom_->setVisible(true);
            syncCoverVisibilityWithPower();
            if (refletLcd_) refletLcd_->setVisible(true);
            lcdHiddenForPopup_ = false;
            needsRedraw = true;
        }
        
        // Update power off countdown
        if (powerOffCountdownActive_) {
            powerOffCountdownMs_ -= static_cast<int>(deltaTime * 1000);
            if (powerOffCountdownMs_ <= 0) {
                powerOffCountdownActive_ = false;
                powerOffCountdownMs_ = 0;
            }
        }
        
        // Update equalizer animation (only if power is ON)
        if (powerButton_ && powerButton_->getState()) {
            updateEqualizer(deltaTime);
        }
        
        // Update text scrolling animation
        if (lcdTop_) {
            lcdTop_->updateAnimation(1);
        }

        // Keep popup matrix text scrolling smoothly while IR learning popup is shown.
        if (irLearningPopupVisible) {
            needsRedraw = true;
        }
        
        // Always render when using mouse to keep cursor updated
        if (needsRedraw || useMouse_) {
            render();
        }
    }
    
    const char* getName() const override {
        return "LCD Interface Plugin";
    }
    
    const char* getVersion() const override {
        return "2.0.0";
    }
    
    bool isRunning() const override {
        return running_;
    }

private:
    bool initMouse() {
        FILE* debugLog = fopen("/tmp/mouse_init_debug.log", "w");
        if (debugLog) {
            fprintf(debugLog, "[INIT] Starting MouseInputV2 initialization\n");
            fflush(debugLog);
        }
        
        // Initialiser MouseInputV2 (système multi-thread avec thread de polling indépendant)
        mouseInput_ = std::make_unique<MouseInputV2>(fb_.width, fb_.height);
        if (debugLog) {
            fprintf(debugLog, "[INIT] MouseInputV2 object created\n");
            fflush(debugLog);
        }
        
        // Initialiser la position du curseur au centre de l'interface (zone offsettee)
        // Cela garantit que le curseur est visible et dans la zone utile au lancement
        int initX = offset_x_ + (width_ > 0 ? width_ / 2 : fb_.width / 2);
        int initY = offset_y_ + (height_ > 0 ? height_ / 2 : fb_.height / 2);
        initX = std::clamp(initX, 0, fb_.width - 1);
        initY = std::clamp(initY, 0, fb_.height - 1);
        mouseInput_->setInitialCursorPosition(initX, initY);
        if (debugLog) {
            fprintf(debugLog, "[INIT] Initial cursor position set\n");
            fflush(debugLog);
        }
        
        // Enregistrer le callback pour gérer les événements
        mouseInput_->registerEventCallback([this](const MouseEvent& event) {
            this->handleMouseInputEvent(event);
        });
        if (debugLog) {
            fprintf(debugLog, "[INIT] Event callback registered\n");
            fflush(debugLog);
        }
        
        if (debugLog) {
            fprintf(debugLog, "[DEBUG] Attempting to initialize MouseInputV2...\n");
            fflush(debugLog);
        }
        if (!mouseInput_->init()) {
            if (debugLog) {
                fprintf(debugLog, "[ERROR] MouseInputV2 init failed\n");
                fflush(debugLog);
            }
            runtime_log::errorf("MouseInputV2 init failed");
            mouseInput_.reset();
            if (debugLog) {
                fclose(debugLog);
            }
            return false;
        }
        if (debugLog) {
            fprintf(debugLog, "[DEBUG] MouseInputV2 initialized successfully\n");
            fflush(debugLog);
        }
        
        // Configuration du lissage dès l'initialisation
        auto& config = mouseInput_->getConfig();
        config.enableSmoothing = true;
        config.enableAcceleration = true;
        config.smoothFactor = 0.85f;
        
        if (debugLog) {
            fprintf(debugLog, "[SUCCESS] Mouse initialization completed successfully\n");
            fprintf(debugLog, "[DEBUG] useMouse_ = true at the end of initMouse\n");
            fflush(debugLog);
            fclose(debugLog);
        }
        return true;
    }

    void shutdownMouse() {
        // Fermer MouseInputV2 (arrête le thread de polling)
        if (mouseInput_) {
            mouseInput_->close();
            mouseInput_.reset();
        }
        
    }

    void handleMouseInputEvent(const MouseEvent& event) {
        // Gestion des événements de MouseInputV2 via callback
        static FILE* logfile = fopen("/tmp/mouse_events.log", "a");
        
        switch (event.type) {
            case MouseEvent::LEFT_BUTTON_DOWN:
                mouseDown_ = true;
                {
                    int x = event.x;
                    int y = event.y;
                    clampToInterfaceArea(x, y);
                    mouseX_ = x;
                    mouseY_ = y;
                }
                if (logfile) { 
                    fprintf(logfile, "[MouseV2] LEFT_BUTTON_DOWN at (%d, %d)\n", mouseX_, mouseY_); 
                    fflush(logfile); 
                }
                {
                    TouchEvent te{TouchEvent::TOUCH_DOWN, mouseX_, mouseY_};
                    handleTouch(te);
                }
                break;
                
            case MouseEvent::LEFT_BUTTON_UP:
                mouseDown_ = false;
                {
                    int x = event.x;
                    int y = event.y;
                    clampToInterfaceArea(x, y);
                    mouseX_ = x;
                    mouseY_ = y;
                }
                if (logfile) { 
                    fprintf(logfile, "[MouseV2] LEFT_BUTTON_UP at (%d, %d)\n", mouseX_, mouseY_); 
                    fflush(logfile); 
                }
                {
                    TouchEvent te{TouchEvent::TOUCH_UP, mouseX_, mouseY_};
                    handleTouch(te);
                }
                break;
                
            case MouseEvent::MOVE:
                {
                    int x = event.x;
                    int y = event.y;
                    clampToInterfaceArea(x, y);
                    mouseX_ = x;
                    mouseY_ = y;
                }
                if (mouseDown_) {
                    TouchEvent te{TouchEvent::TOUCH_MOVE, mouseX_, mouseY_};
                    handleTouch(te);
                }
                break;
                
            case MouseEvent::RIGHT_BUTTON_DOWN:
            case MouseEvent::RIGHT_BUTTON_UP:
            case MouseEvent::MIDDLE_BUTTON_DOWN:
            case MouseEvent::MIDDLE_BUTTON_UP:
            case MouseEvent::WHEEL_UP:
            case MouseEvent::WHEEL_DOWN:
                if ((event.type == MouseEvent::WHEEL_UP || event.type == MouseEvent::WHEEL_DOWN) &&
                    bluetoothPopup_ && bluetoothPopup_->isVisible()) {
                    int x = event.x;
                    int y = event.y;
                    clampToInterfaceArea(x, y);
                    int deltaLines = (event.type == MouseEvent::WHEEL_UP) ? -1 : 1;
                    if (bluetoothPopup_->handleWheel(x, y, deltaLines)) {
                        render();
                    }
                }
                if (logfile) {
                    fprintf(logfile, "[MouseV2] Event type=%d at (%d, %d)\n", event.type, event.x, event.y);
                    fflush(logfile);
                }
                break;
                
            default:
                break;
        }
    }
    

    bool isPowerOn() const {
        return powerButton_ && powerButton_->getState();
    }

    void syncCoverVisibilityWithPower() {
        if (coverArtDisplay_) {
            coverArtDisplay_->setCoverImageVisible(isPowerOn());
        }
    }

    void clampToInterfaceArea(int& x, int& y) const {
        int areaW = (width_ > 0) ? width_ : fb_.width;
        int areaH = (height_ > 0) ? height_ : fb_.height;
        if (areaW <= 0 || areaH <= 0) {
            return;
        }
        int minX = std::max(0, offset_x_);
        int minY = std::max(0, offset_y_);
        int maxX = std::min(fb_.width - 1, minX + areaW - 1);
        int maxY = std::min(fb_.height - 1, minY + areaH - 1);
        x = std::clamp(x, minX, maxX);
        y = std::clamp(y, minY, maxY);
    }

    TouchEvent convertTouchToMouseCoordinates(const TouchEvent& touchEvent) const {
        TouchEvent converted = touchEvent;

        const int areaW = (width_ > 0) ? width_ : fb_.width;
        const int areaH = (height_ > 0) ? height_ : fb_.height;
        if (areaW <= 0 || areaH <= 0) {
            return converted;
        }

        converted.x = offset_x_ + std::clamp(touchEvent.x, 0, areaW - 1);
        converted.y = offset_y_ + std::clamp(touchEvent.y, 0, areaH - 1);
        clampToInterfaceArea(converted.x, converted.y);
        return converted;
    }

    struct WidgetSpec {
        std::string name;
        Widget::Rect rect;
        std::string image_on;
        std::string image_off;
        std::string base_image;
        float zoom_factor{1.0f};
        float icon_scale{0.5f};
        int columns{14};
        int rectangles{12};
        bool stereo{false};
        int display_width{0};
        int display_height{0};
        int layer{1};  // Default layer 1
        bool disabled{false};
        char key_event{'\0'};
        bool momentary{false};
        int msg1_x{0};
        int msg1_y{0};
        int msg2_x{0};
        int msg2_y{0};
        int eq_x{0};
        int eq_y{0};
        int eq_width{0};
        int eq_height{0};
    };
    
    std::vector<WidgetSpec> parseWidgets() {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            throw std::runtime_error("Failed to load ressources.json from bundle");
        }
        
        std::vector<WidgetSpec> widgets;
        
        try {
            json j = json::parse(content);
            
            // Parse buttons
            if (j.contains("buttons") && j["buttons"].is_array()) {
                for (const auto& btn : j["buttons"]) {
                    WidgetSpec w;
                    w.name = btn.value("name", "");
                    if (btn.contains("top_left") && btn["top_left"].is_array() && btn["top_left"].size() >= 2) {
                        w.rect.x = btn["top_left"][0];
                        w.rect.y = btn["top_left"][1];
                    }
                    w.image_on = btn.value("image_on", "");
                    w.image_off = btn.value("image_off", "");
                    w.base_image = btn.value("base_image", "bouton.png");
                    w.icon_scale = btn.value("icon_scale", 0.5f);
                    w.display_width = btn.value("display_width", 0);
                    w.display_height = btn.value("display_height", 0);
                    w.rect.w = w.display_width;
                    w.rect.h = w.display_height;
                    w.layer = btn.value("layer", 1);
                    w.disabled = btn.value("disabled", false);
                    const std::string keyEvent = btn.value("key_event", std::string());
                    w.key_event = keyEvent.empty() ? '\0' : keyEvent[0];
                    w.momentary = btn.value("momentary", false);
                    w.zoom_factor = 1.0f;
                    widgets.push_back(w);
                }
            }
            
            // Parse displays (lcd_top, lcd_bottom, cover_art)
            if (j.contains("displays") && j["displays"].is_array()) {
                for (const auto& disp : j["displays"]) {
                    WidgetSpec w;
                    w.name = disp.value("name", "");
                    if (disp.contains("top_left") && disp["top_left"].is_array() && disp["top_left"].size() >= 2) {
                        w.rect.x = disp["top_left"][0];
                        w.rect.y = disp["top_left"][1];
                    }
                    
                    // For LCD displays, use "image" field
                    if (disp.contains("image")) {
                        w.image_on = disp["image"];
                        w.image_off = "";
                    }
                    
                    w.display_width = disp.value("display_width", 0);
                    w.display_height = disp.value("display_height", 0);
                    w.rect.w = w.display_width;
                    w.rect.h = w.display_height;
                    w.layer = disp.value("layer", 1);
                    w.disabled = disp.value("disabled", false);
                    w.zoom_factor = 1.0f;
                    
                    // LCD specific parameters
                    w.columns = disp.value("columns", 14);
                    w.rectangles = disp.value("rectangles", 12);
                    w.stereo = disp.value("stereo", false);
                    
                    // Message positions
                    if (disp.contains("msg1_top_left") && disp["msg1_top_left"].is_array() && disp["msg1_top_left"].size() >= 2) {
                        w.msg1_x = disp["msg1_top_left"][0];
                        w.msg1_y = disp["msg1_top_left"][1];
                    }
                    if (disp.contains("msg2_top_left") && disp["msg2_top_left"].is_array() && disp["msg2_top_left"].size() >= 2) {
                        w.msg2_x = disp["msg2_top_left"][0];
                        w.msg2_y = disp["msg2_top_left"][1];
                    }
                    
                    // Equalizer parameters
                    if (disp.contains("eq_top_left") && disp["eq_top_left"].is_array() && disp["eq_top_left"].size() >= 2) {
                        w.eq_x = disp["eq_top_left"][0];
                        w.eq_y = disp["eq_top_left"][1];
                    }
                    w.eq_width = disp.value("eq_display_width", 0);
                    w.eq_height = disp.value("eq_display_height", 0);
                    
                    widgets.push_back(w);
                }
            }
            
            // Parse reflet widgets
            if (j.contains("reflet") && j["reflet"].is_array()) {
                for (const auto& ref : j["reflet"]) {
                    WidgetSpec w;
                    w.name = ref.value("name", "");
                    if (ref.contains("top_left") && ref["top_left"].is_array() && ref["top_left"].size() >= 2) {
                        w.rect.x = ref["top_left"][0];
                        w.rect.y = ref["top_left"][1];
                    }
                    w.image_on = ref.value("image", "");
                    w.display_width = ref.value("display_width", 0);
                    w.display_height = ref.value("display_height", 0);
                    w.rect.w = w.display_width;
                    w.rect.h = w.display_height;
                    w.layer = ref.value("layer", 2);
                    w.disabled = ref.value("disabled", false);
                    w.zoom_factor = 1.0f;
                    widgets.push_back(w);
                }
            }
            
        } catch (const json::exception& e) {
            throw std::runtime_error(std::string("JSON parsing error: ") + e.what());
        }

        return widgets;
    }

    std::vector<WidgetSpec> parseImageWidgets() {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            throw std::runtime_error("Failed to load ressources.json from bundle");
        }

        std::vector<WidgetSpec> widgets;

        try {
            json j = json::parse(content);

            if (!j.contains("images") || !j["images"].is_array()) {
                return widgets;
            }

            for (const auto& img : j["images"]) {
                WidgetSpec w;
                w.name = img.value("name", "");
                if (img.contains("top_left") && img["top_left"].is_array() && img["top_left"].size() >= 2) {
                    w.rect.x = img["top_left"][0];
                    w.rect.y = img["top_left"][1];
                }
                w.image_on = img.value("image", "");
                w.display_width = img.value("display_width", 0);
                w.display_height = img.value("display_height", 0);
                w.rect.w = w.display_width;
                w.rect.h = w.display_height;
                w.layer = img.value("layer", 0);
                w.disabled = img.value("disabled", false);
                widgets.push_back(w);
            }
        } catch (const json::exception& e) {
            throw std::runtime_error(std::string("JSON parsing error: ") + e.what());
        }

        return widgets;
    }

    static char parseCommandChar(const json& node, const char* key, char fallback) {
        if (!node.contains(key) || !node[key].is_string()) {
            return fallback;
        }
        const std::string value = node[key].get<std::string>();
        if (value.empty()) {
            return fallback;
        }
        return value[0];
    }

    void sendBluetoothCommand(char command) {
        if (!engine_ || command == '\0') {
            return;
        }
        engine_->executeCommand(command);
    }

    void loadBluetoothCommandsFromJson() {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            return;
        }

        try {
            json j = json::parse(content);

            if (j.contains("buttons") && j["buttons"].is_array()) {
                for (const auto& btn : j["buttons"]) {
                    if (btn.value("name", "") != "bluetooth") {
                        continue;
                    }
                    btCmdToggle_ = parseCommandChar(btn, "key_event", btCmdToggle_);
                    btCmdScanInput_ = parseCommandChar(btn, "long_press_command", btCmdScanInput_);
                    break;
                }
            }

            if (j.contains("popups") && j["popups"].is_array()) {
                for (const auto& popup : j["popups"]) {
                    if (popup.value("name", "") != "bluetooth_popup") {
                        continue;
                    }

                    btCmdScanOutput_ = parseCommandChar(popup, "scan_output_command", btCmdScanOutput_);
                    btCmdCancelSelection_ = parseCommandChar(popup, "cancel_command", btCmdCancelSelection_);
                    btCmdSelectBase_ = parseCommandChar(popup, "select_base_command", btCmdSelectBase_);
                    btCmdMaxSelectable_ = popup.value("select_max", btCmdMaxSelectable_);

                    if (btCmdMaxSelectable_ <= 0 || btCmdMaxSelectable_ > kBtCmdMaxSelectableDefault) {
                        btCmdMaxSelectable_ = kBtCmdMaxSelectableDefault;
                    }
                    break;
                }
            }
        } catch (const json::exception&) {
        }
    }

    Image loadPNGFromBundle(const std::string& fileName) {
        std::vector<uint8_t> imageData = ResourceLoader::getFile("ressources/" + fileName);
        if (imageData.empty()) {
            throw std::runtime_error("Missing resource in bundle: " + fileName);
        }
        return PNGLoader::loadPNGFromMemory(imageData, fileName);
    }

    void createImageWidgets(const std::vector<WidgetSpec>& specs) {
        for (const auto& spec : specs) {
            if (spec.image_on.empty()) {
                continue;
            }
            try {
                Image panelImage = loadPNGFromBundle(spec.image_on);
                int finalWidth = spec.display_width > 0 ? spec.display_width : panelImage.w;
                int finalHeight = spec.display_height > 0 ? spec.display_height : panelImage.h;
                if (finalWidth > 0 && finalHeight > 0 &&
                    (panelImage.w != finalWidth || panelImage.h != finalHeight)) {
                    panelImage = resizeImage(panelImage, finalWidth, finalHeight);
                }

                Widget::Rect rect{spec.rect.x + offset_x_, spec.rect.y + offset_y_, finalWidth, finalHeight};
                auto widget = std::make_unique<DisplayWidget>(spec.name, rect, panelImage);
                widget->setVisible(!spec.disabled);
                widget->setLayer(spec.layer);
                widgets_.push_back(std::move(widget));
            } catch (const std::exception& e) {
                if (isRuntimeVerbose()) {
                    runtime_log::verbosef(true, "Warning: Could not load image widget %s: %s\n", spec.name.c_str(), e.what());
                }
            }
        }
    }
    
    void createDisplays(const std::vector<WidgetSpec>& specs) {
        for (const auto& spec : specs) {
            std::string imageFile = !spec.image_on.empty() ? spec.image_on : spec.image_off;
            if (spec.name != "lcd_top" && spec.name != "lcd_bottom" && spec.name != "cover_art" && spec.name != "reflet_lcd") {
                continue;
            }
            
            try {
                Image panelImage;
                if (!imageFile.empty()) {
                    panelImage = loadPNGFromBundle(imageFile);
                } else {
                    // Create transparent background for cover art
                    panelImage.w = spec.display_width;
                    panelImage.h = spec.display_height;
                    panelImage.bgra.resize(static_cast<size_t>(panelImage.w) * panelImage.h * 4, 0);
                }

                int finalWidth = spec.display_width > 0 ? spec.display_width : panelImage.w;
                int finalHeight = spec.display_height > 0 ? spec.display_height : panelImage.h;
                if (finalWidth > 0 && finalHeight > 0 &&
                    (panelImage.w != finalWidth || panelImage.h != finalHeight)) {
                    panelImage = resizeImage(panelImage, finalWidth, finalHeight);
                }

                // Apply offset to center CD player on larger screens
                Widget::Rect rect{spec.rect.x + offset_x_, spec.rect.y + offset_y_, finalWidth, finalHeight};
                
                if (spec.name == "lcd_top") {
                    auto lcd = std::make_unique<MatrixTextDisplay>(spec.name, rect, panelImage);
                    lcd->setTopText("CD PLAYER");
                    lcd->setBottomText("READY");
                    lcd->setEnabled(false);
                    lcd->setVisible(!spec.disabled);
                    lcd->setLayer(spec.layer);
                    // Set message positions from JSON (msg1_x and msg2_x can be 0, so check both x and y)
                    if (spec.msg1_y > 0 || spec.msg2_y > 0) {
                        lcd->setMessagePositions(spec.msg1_x + offset_x_, spec.msg1_y + offset_y_, 
                                                spec.msg2_x + offset_x_, spec.msg2_y + offset_y_);
                    }
                    lcdTop_ = lcd.get();
                    widgets_.push_back(std::move(lcd));
                } else if (spec.name == "lcd_bottom") {
                    auto lcd = std::make_unique<EqualizerDisplay>(spec.name, rect, panelImage);
                    lcd->setEqualizerConfig(spec.columns, spec.rectangles);
                    if (spec.eq_width > 0 && spec.eq_height > 0) {
                        lcd->setEqualizerDisplay(spec.eq_x + offset_x_, spec.eq_y + offset_y_, 
                                                spec.eq_width, spec.eq_height);
                    }
                    lcd->setEnabled(true);
                    lcd->setVisible(!spec.disabled);
                    lcd->setLayer(spec.layer);
                    lcdBottom_ = lcd.get();
                    eqColumns_ = spec.columns;
                    eqRectangles_ = spec.rectangles;
                    eqStereo_ = spec.stereo;  // Store stereo config
                    widgets_.push_back(std::move(lcd));
                    
                    // Connecter l'adaptateur spectre au widget égaliseur
                    // On va le faire après avoir accès au PlayerEngine
                } else if (spec.name == "reflet_lcd") {
                    // Load static reflet widget to overlay on LCD displays
                    Image refletImage = loadPNGFromBundle(spec.image_on);
                    if (refletImage.w != rect.w || refletImage.h != rect.h) {
                        refletImage = resizeImage(refletImage, rect.w, rect.h);
                    }
                    auto widget = std::make_unique<DisplayWidget>(spec.name, rect, refletImage);
                    widget->setVisible(!spec.disabled);
                    widget->setLayer(spec.layer);
                    refletLcd_ = widget.get();
                    widgets_.push_back(std::move(widget));
                } else if (spec.name == "cover_art") {
                    auto cover = std::make_unique<CoverArtDisplay>(spec.name, rect, panelImage);
                    cover->setEnabled(true);
                    cover->setVisible(!spec.disabled);
                    cover->setLayer(spec.layer);
                    coverArtDisplay_ = cover.get();
                    widgets_.push_back(std::move(cover));
                }
            } catch (const std::exception& e) {
                if (isRuntimeVerbose()) {
                    runtime_log::verbosef(true, "Warning: Could not load display %s: %s\n", spec.name.c_str(), e.what());
                }
            }
        }
    }
    
    void createButtons(const std::vector<WidgetSpec>& specs) {
        auto applyPowerState = [this](bool isOn, bool triggerCdDetect) {
            if (!isOn) {
                for (auto& widget : widgets_) {
                    if (widget->getName() != "power") {
                        if (auto* btn = dynamic_cast<Button*>(widget.get())) {
                            btn->setEnabled(false);
                            btn->setState(false);
                        }
                    }
                }

                if (lcdTop_) lcdTop_->setEnabled(false);
                if (lcdBottom_) lcdBottom_->setEnabled(false);
                if (coverArtDisplay_) coverArtDisplay_->setEnabled(false);
                syncCoverVisibilityWithPower();

                powerOffCountdownActive_ = true;
                powerOffCountdownMs_ = 5000;
                render();
                return;
            }

            for (auto& widget : widgets_) {
                if (widget->getName() != "power") {
                    if (auto* btn = dynamic_cast<Button*>(widget.get())) {
                        if (!btn->isVisible()) {
                            continue;
                        }
                        btn->setEnabled(true);
                    }
                }
            }

            if (lcdTop_) lcdTop_->setEnabled(true);
            if (lcdBottom_) lcdBottom_->setEnabled(true);
            if (coverArtDisplay_) coverArtDisplay_->setEnabled(true);
            syncCoverVisibilityWithPower();

            powerOffCountdownActive_ = false;
            powerOffCountdownMs_ = 0;

            if (triggerCdDetect) {
                std::thread([this] {
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    if (engine_) {
                        engine_->executeCommand('d');
                    }
                }).detach();
            }

            render();
        };

        auto powerCallback = [this, applyPowerState](bool isOn) {
            applyPowerState(isOn, isOn);
        };
        
        for (const auto& spec : specs) {
            std::string offPath = spec.image_off.empty() ? "" : spec.image_off;
            std::string onPath = spec.image_on.empty() ? "" : spec.image_on;
            if (offPath.empty() || onPath.empty()) {
                std::string fileName = spec.name;
                std::replace(fileName.begin(), fileName.end(), '-', '_');
                offPath = fileName + "_off.png";
                onPath = fileName + "_on.png";
            }
            
            try {
                Image offImage = loadPNGFromBundle(offPath);
                Image onImage = loadPNGFromBundle(onPath);
                std::string basePath = spec.base_image.empty() ? "bouton.png" : spec.base_image;
                Image baseImage = loadPNGFromBundle(basePath);
                int finalWidth = spec.display_width > 0 ? spec.display_width : offImage.w;
                int finalHeight = spec.display_height > 0 ? spec.display_height : offImage.h;
                if (finalWidth > 0 && finalHeight > 0 &&
                    (offImage.w != finalWidth || offImage.h != finalHeight)) {
                    offImage = resizeImage(offImage, finalWidth, finalHeight);
                    onImage = resizeImage(onImage, finalWidth, finalHeight);
                    baseImage = resizeImage(baseImage, finalWidth, finalHeight);
                }
                // Apply offset to center CD player on larger screens
                Widget::Rect rect{spec.rect.x + offset_x_, spec.rect.y + offset_y_, finalWidth, finalHeight};
                
                if (spec.name == "power") {
                    auto btn = std::make_unique<InteractiveButtonWithBase>(
                        spec.name, rect, baseImage, onImage, offImage, '\0', true, powerCallback);
                    btn->setIconScale(spec.icon_scale);
                    btn->setEnabled(true);
                    btn->setVisible(!spec.disabled);
                    btn->setLayer(spec.layer);
                    powerButton_ = btn.get();
                    widgets_.push_back(std::move(btn));
                } else {
                    char keyEvent = spec.key_event;
                    bool isMomentary = spec.momentary;
                    
                    if (spec.name == "play") {
                        keyEvent = 'p';
                        isMomentary = false;
                    } else if (keyEvent == '\0' && spec.name == "bluetooth") {
                        keyEvent = btCmdToggle_;
                        isMomentary = false;
                    } else if (keyEvent == '\0' && spec.name == "previous") {
                        keyEvent = 'b';
                        isMomentary = true;
                    } else if (keyEvent == '\0' && spec.name == "next") {
                        keyEvent = 'n';
                        isMomentary = true;
                    } else if (keyEvent == '\0' && spec.name == "stop") {
                        keyEvent = 's';
                        isMomentary = true;
                    } else if (keyEvent == '\0' && spec.name == "eject") {
                        keyEvent = 'e';
                        isMomentary = true;
                    }
                    
                    auto btn = std::make_unique<InteractiveButtonWithBase>(
                        spec.name, rect, baseImage, onImage, offImage, keyEvent, false, nullptr, isMomentary);
                    btn->setIconScale(spec.icon_scale);
                    btn->setEnabled(false);
                    btn->setVisible(!spec.disabled);
                    btn->setLayer(spec.layer);
                    
                    if (spec.name == "play") {
                        playButton_ = btn.get();
                    } else if (spec.name == "bluetooth") {
                        bluetoothButton_ = btn.get();
                        btn->setLongPressCallback([this]() {
                            triggerBluetoothInputSelection();
                        });
                    }
                    
                    widgets_.push_back(std::move(btn));
                }
            } catch (const std::exception& e) {
                if (isRuntimeVerbose()) {
                    runtime_log::verbosef(true, "Warning: Could not load button %s: %s\n", spec.name.c_str(), e.what());
                }
            }
        }
    }
    
    void handleTouch(const TouchEvent& event) {
        if (irLearningPopup_ && irLearningPopup_->isVisible()) {
            bool handled = false;
            if (event.type == TouchEvent::TOUCH_DOWN) {
                handled = irLearningPopup_->handleTouch(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_MOVE) {
                handled = irLearningPopup_->handleTouchMove(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_UP) {
                handled = irLearningPopup_->handleTouchUp(event.x, event.y);
            }

            if (handled) {
                render();
                return;
            }
        }

        if (bluetoothPinPopup_ && bluetoothPinPopup_->isVisible()) {
            bool handled = false;

            if (event.type == TouchEvent::TOUCH_DOWN) {
                handled = bluetoothPinPopup_->handleTouch(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_MOVE) {
                handled = bluetoothPinPopup_->handleTouchMove(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_UP) {
                handled = bluetoothPinPopup_->handleTouchUp(event.x, event.y);
            }

            if (handled) {
                render();
                return;
            }
        }

        if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
            bool handled = false;

            if (event.type == TouchEvent::TOUCH_DOWN) {
                handled = bluetoothPopup_->handleTouch(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_MOVE) {
                handled = bluetoothPopup_->handleTouchMove(event.x, event.y);
            } else if (event.type == TouchEvent::TOUCH_UP) {
                handled = bluetoothPopup_->handleTouchUp(event.x, event.y);
            }

            if (handled) {
                render();
                return;
            }
        }

        if (event.type == TouchEvent::TOUCH_DOWN) {
            if (powerOffCountdownActive_) {
                for (const auto& widget : widgets_) {
                    if (widget->getName() == "power" || !widget->isVisible()) {
                        continue;
                    }
                    const auto& b = widget->getBounds();
                    if (event.x >= b.x && event.x < b.x + b.w &&
                        event.y >= b.y && event.y < b.y + b.h) {
                        if (powerButton_) {
                            powerButton_->setState(true);
                        }
                        for (auto& w : widgets_) {
                            if (w->getName() != "power") {
                                if (auto* btn = dynamic_cast<Button*>(w.get())) {
                                    if (!btn->isVisible()) {
                                        continue;
                                    }
                                    btn->setEnabled(true);
                                }
                            }
                        }
                        if (lcdTop_) lcdTop_->setEnabled(true);
                        if (lcdBottom_) lcdBottom_->setEnabled(true);
                        if (coverArtDisplay_) coverArtDisplay_->setEnabled(true);
                        syncCoverVisibilityWithPower();
                        powerOffCountdownActive_ = false;
                        powerOffCountdownMs_ = 0;
                        break;
                    }
                }
            }

            for (auto& widget : widgets_) {
                if (widget->handleTouch(event.x, event.y)) {
                    lastTouchedWidget_ = widget.get();
                    if (auto* btn = dynamic_cast<InteractiveButtonWithBase*>(widget.get())) {
                        // Skip direct executeCommand for bluetooth button:
                        // toggle on TOUCH_UP + update() state detection handles the flow
                        if (btn->getKeyEvent() != '\0' && btn != bluetoothButton_ && engine_) {
                            engine_->executeCommand(btn->getKeyEvent());
                        }
                    }
                    render();
                    break;
                }
            }
        } else if (event.type == TouchEvent::TOUCH_UP) {
            if (auto* pressedBtn = dynamic_cast<InteractiveButtonWithBase*>(lastTouchedWidget_)) {
                pressedBtn->handleTouchRelease();
                if (pressedBtn == bluetoothButton_) {
                    handleBluetoothButtonRelease();
                }
            }

            for (auto& widget : widgets_) {
                if (widget.get() == lastTouchedWidget_) {
                    continue;
                }
                if (auto* btn = dynamic_cast<InteractiveButtonWithBase*>(widget.get())) {
                    btn->cancelTouchPress();
                }
            }

            lastTouchedWidget_ = nullptr;
            render();
        } else if (event.type == TouchEvent::TOUCH_MOVE) {
            // Ignore moves for buttons
        }
    }
    
    void handlePlayerEvent(const PlayerEvent& event) {
        switch (event.type) {
            case PlayerEvent::TRACK_CHANGED: {
                if (event.trackCount > 0) {
                    cdTrackCount_ = event.trackCount;
                }
                currentTrack_ = event.intValue;
                updateLcdForPlayback(currentTrack_, event.currentTime);
                render();
                break;
            }
            case PlayerEvent::PLAY_STATE_CHANGED: {
                bool isPlaying = event.boolValue;
                
                // Start/stop spectrum analyzer based on playback state
                if (spectrum_adapter_) {
                    if (isPlaying) {
                        spectrum_adapter_->start();
                    } else {
                        spectrum_adapter_->stop();
                    }
                }
                
                // Update play button state: ON if playing, OFF if not
                if (playButton_) {
                    playButton_->setState(isPlaying);
                }
                
                if (event.trackCount > 0) {
                    cdTrackCount_ = event.trackCount;
                }
                if (currentTrack_ == 0 && event.intValue > 0) {
                    currentTrack_ = event.intValue;
                }
                if (isPlaying) {
                    updateLcdForPlayback(currentTrack_, event.currentTime);
                } else {
                    updateLcdForCdInit();
                }
                render();
                break;
            }
            case PlayerEvent::CD_INSERTED:
                if (event.trackCount > 0) {
                    cdTrackCount_ = event.trackCount;
                }
                trackDurations_ = event.trackDurations;
                currentTrack_ = 1;
                // If metadata already provided in this first event, store/display immediately
                if (!event.artist.empty() || !event.album.empty() || !event.trackTitles.empty()) {
                    musicbrainzid_ = event.mbDiscId;
                    releaseId_ = event.releaseId;
                    artist_ = event.artist;
                    album_ = event.album;
                    trackTitles_ = event.trackTitles;
                    
                    // Try to load cover art from cache/download
                    std::string coverPath;
                    if (!releaseId_.empty()) {
                        // Try cache first, then download from coverartarchive.org
                        if (downloadAndCacheCover(releaseId_, coverPath)) {
                            loadCoverArt(coverPath);
                        }
                    }
                }
                recomputeAlbumDuration();
                updateLcdForCdInit();
                render();
                break;
            case PlayerEvent::CD_EJECTED:
                cdTrackCount_ = 0;
                trackDurations_.clear();
                trackTitles_.clear();
                artist_.clear();
                album_.clear();
                musicbrainzid_.clear();
                albumDuration_ = 0;
                currentTrack_ = 0;
                clearCoverArt();  // Clear cover art display
                if (lcdTop_) {
                    lcdTop_->setTopText("NO DISC");
                    lcdTop_->setBottomText("");
                }
                render();
                break;
            case PlayerEvent::CD_METADATA: {
                    // Store MusicBrainz metadata
                    musicbrainzid_ = event.mbDiscId;
                    releaseId_ = event.releaseId;
                    artist_ = event.artist;
                    album_ = event.album;
                    trackTitles_ = event.trackTitles;
                    
                    // Try to load cover art from cache/download
                    std::string coverPath;
                    if (!releaseId_.empty()) {
                        // Try cache first, then download from coverartarchive.org
                        if (downloadAndCacheCover(releaseId_, coverPath)) {
                            loadCoverArt(coverPath);
                        } else {
                            // Fallback: try local cover based on artist/album names
                            std::string sanitizedArtist = artist_;
                            std::string sanitizedAlbum = album_;
                            std::replace(sanitizedArtist.begin(), sanitizedArtist.end(), ' ', '_');
                            std::replace(sanitizedAlbum.begin(), sanitizedAlbum.end(), ' ', '_');
                            std::string localCoverPath = "plugins/player_champagne/ressources/covers/" + sanitizedArtist + "_" + sanitizedAlbum + ".png";
                            loadCoverArt(localCoverPath);
                        }
                    } else {
                        // No Release ID, try local cover as fallback
                        std::string sanitizedArtist = artist_;
                        std::string sanitizedAlbum = album_;
                        std::replace(sanitizedArtist.begin(), sanitizedArtist.end(), ' ', '_');
                        std::replace(sanitizedAlbum.begin(), sanitizedAlbum.end(), ' ', '_');
                        std::string localCoverPath = "plugins/player_champagne/ressources/covers/" + sanitizedArtist + "_" + sanitizedAlbum + ".png";
                        loadCoverArt(localCoverPath);
                    }
                    
                    recomputeAlbumDuration();
                    updateLcdForCdInit();
                    render();
                }
                break;
            case PlayerEvent::BLUETOOTH_DEVICE_LIST: {
                // Queue device list for main thread processing (thread safety)
                {
                    std::lock_guard<std::mutex> lock(bluetoothDevicesMutex_);
                    pendingBluetoothDevices_.clear();
                    for (const auto& device : event.bluetoothDevices) {
                        BluetoothPopupWindow::BluetoothDeviceItem item;
                        item.name = device.name;
                        item.address = device.address;
                        item.paired = device.paired;
                        item.connected = device.connected;
                        pendingBluetoothDevices_.push_back(item);
                    }
                }
                bluetoothDeviceListPending_.store(true);
                break;
            }
            case PlayerEvent::BLUETOOTH_CONNECTED: {
                pendingBluetoothConnectedAddress_ = event.stringValue;
                bluetoothConnectedPending_.store(true);
                break;
            }
            case PlayerEvent::BLUETOOTH_DISCONNECTED: {
                pendingBluetoothDisconnectedReason_ = event.stringValue;
                bluetoothDisconnectedPending_.store(true);
                break;
            }
            case PlayerEvent::REMOTE_COMMAND: {
                if (animateButtonForCommand(event.commandChar)) {
                    render();
                }
                break;
            }
            case PlayerEvent::IR_LEARNING: {
                if (!irLearningPopup_) {
                    break;
                }

                hideLcdForPopup();

                if (event.irLearningStage == kIrLearningStageRequired) {
                    irLearningPopup_->showLearning();
                    irLearningPopup_->updateStep(event.irButtonName, event.irStepIndex, event.irTotalSteps);
                } else if (event.irLearningStage == kIrLearningStageStep) {
                    irLearningPopup_->updateStep(event.irButtonName, event.irStepIndex, event.irTotalSteps);
                } else if (event.irLearningStage == kIrLearningStageCompleted) {
                    irLearningPopup_->showDecision();
                } else if (event.irLearningStage == kIrLearningStageCancelled ||
                           event.irLearningStage == kIrLearningStageFailed) {
                    irLearningPopup_->showCancelled();
                    irLearningPopup_->setVisible(false);
                }

                render();
                break;
            }
            case PlayerEvent::PLAYER_ERROR: {
                bluetoothConnectFailedPending_.store(true);
                break;
            }
            default:
                break;
        }
    }

    void enqueuePlayerEvent(const PlayerEvent& event) {
        std::lock_guard<std::mutex> lock(playerEventsMutex_);
        pendingPlayerEvents_.push_back(event);
    }

    bool animateButtonForCommand(char cmd) {
        if (cmd == '\0') {
            return false;
        }

        // Dedicated remote power command: use the exact power button callback path.
        if (cmd == 'P' && powerButton_ && powerButton_->isVisible()) {
            powerButton_->toggle();
            return true;
        }

        bool changed = false;
        for (auto& widget : widgets_) {
            auto* btn = dynamic_cast<InteractiveButtonWithBase*>(widget.get());
            if (!btn || !btn->isVisible() || !btn->isEnabled()) {
                continue;
            }

            if (btn->getKeyEvent() != cmd) {
                continue;
            }

            // Reuse the same visual behavior as touch: momentary buttons pulse ON then auto-OFF,
            // toggle buttons flip state and then get reconciled by engine events.
            btn->toggle();
            changed = true;
            break;
        }

        return changed;
    }

    void processPendingPlayerEvents() {
        std::deque<PlayerEvent> events;
        {
            std::lock_guard<std::mutex> lock(playerEventsMutex_);
            if (pendingPlayerEvents_.empty()) {
                return;
            }
            events.swap(pendingPlayerEvents_);
        }

        for (const auto& event : events) {
            handlePlayerEvent(event);
        }
    }

    void recomputeAlbumDuration() {
        int total = 0;
        for (int duration : trackDurations_) {
            total += duration;
        }
        albumDuration_ = total;
    }

    std::string formatDuration(int seconds) const {
        if (seconds < 0) seconds = 0;
        if (seconds >= 3600) {
            int hours = seconds / 3600;
            int minutes = (seconds % 3600) / 60;
            int secs = seconds % 60;
            char buf[16];
            snprintf(buf, sizeof(buf), "%d:%02d:%02d", hours, minutes, secs);
            return std::string(buf);
        }
        int minutes = seconds / 60;
        int secs = seconds % 60;
        char buf[16];
        snprintf(buf, sizeof(buf), "%d:%02d", minutes, secs);
        return std::string(buf);
    }

    void updateLcdForCdInit() {
        if (!lcdTop_) return;
        std::string albumDurationStr = formatDuration(albumDuration_);
        char topBuf[64];
        snprintf(topBuf, sizeof(topBuf), "%d pistes - %s", cdTrackCount_, albumDurationStr.c_str());
        lcdTop_->setTopText(topBuf);

        std::string artist = artist_.empty() ? "UNKNOWN ARTIST" : artist_;
        std::string album = album_.empty() ? "UNKNOWN ALBUM" : album_;
        lcdTop_->setBottomText(artist + " - " + album);
    }

    void updateLcdForPlayback(int trackNumber, int currentSeconds) {
        if (!lcdTop_) return;
        int trackDuration = (trackNumber - 1 >= 0 && trackNumber - 1 < static_cast<int>(trackDurations_.size()))
                           ? trackDurations_[trackNumber - 1] : 0;
        std::string curStr = formatDuration(currentSeconds);
        std::string durStr = formatDuration(trackDuration);
        char topBuf[64];
        snprintf(topBuf, sizeof(topBuf), "%d/%d - %s/%s", trackNumber, cdTrackCount_, curStr.c_str(), durStr.c_str());
        lcdTop_->setTopText(topBuf);

        std::string artist = artist_.empty() ? "UNKNOWN ARTIST" : artist_;
        std::string trackTitle;
        if (trackNumber - 1 >= 0 && trackNumber - 1 < static_cast<int>(trackTitles_.size())) {
            trackTitle = trackTitles_[trackNumber - 1];
        } else {
            trackTitle = "Track " + std::to_string(trackNumber);
        }
        lcdTop_->setBottomText(artist + " - " + trackTitle);
    }
    
    void updateEqualizer(float deltaTime) {
        if (!lcdBottom_) return;

        eqAccumulator_ += deltaTime;
        if (eqAccumulator_ < eqRenderInterval_) {
            return;
        }

        eqAccumulator_ = 0.0f;
        eqUpdateCounter_++;

        // Mettre à jour les niveaux du spectre
        // updateLevels() récupère les données du spectre adapter si disponible
        lcdBottom_->updateLevels();

        // Rafraîchir l'affichage à une fréquence limitée
        render();
    }
    
    void drawCursor(std::vector<unsigned char>& fb, int fbWidth, int fbHeight, int x, int y) {
        // Curseur optimisé 30x42 pixels (taille doublée) avec mode blitter
        if (x < 0 || y < 0 || x >= fbWidth || y >= fbHeight) return;
        
        // Curseur 30x42 pixels (doublé de 15x21)
        const int cursorData[42][30] = {
            {1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,1,1,2,2,2,2,2,2,1,1,1,1,1,1,1,1,0,0,0,0,0,0,0,0},
            {1,1,2,2,2,2,1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,1,1,0,0,1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,1,1,0,0,1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0,0,0},
            {1,1,2,2,1,1,0,0,0,0,1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {1,1,1,1,0,0,0,0,0,0,1,1,2,2,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0},
            {0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0}
        };
        
        // Mode blitter optimisé avec copie rapide
        const int cursorWidth = 30;
        const int cursorHeight = 42;
        
        for (int dy = 0; dy < cursorHeight; dy++) {
            for (int dx = 0; dx < cursorWidth; dx++) {
                int px = x + dx;
                int py = y + dy;
                if (px < 0 || px >= fbWidth || py < 0 || py >= fbHeight) continue;
                
                int pixel = cursorData[dy][dx];
                if (pixel == 0) continue; // Transparent
                
                // Blitter optimisé avec accès mémoire direct
                int idx = (py * fbWidth + px) * 4;
                if (pixel == 1) {
                    // Noir (contour) - copie rapide
                    *(int*)&fb[idx] = 0xFF000000; // BGRA
                } else if (pixel == 2) {
                    // Blanc (remplissage) - copie rapide
                    *(int*)&fb[idx] = 0xFFFFFFFF; // BGRA
                }
            }
        }
    }
    
    void render() {
        // ===== NIVEAU 0: Background (fond_ecran) =====
        renderBackground(framebuffer_, fb_.width, fb_.height, offset_x_, offset_y_);
        
        // ===== NIVEAU 1+: Widgets sorted by layer =====
        // Create a vector of widget pointers sorted by layer
        std::vector<Widget*> sortedWidgets;
        for (const auto& widget : widgets_) {
            sortedWidgets.push_back(widget.get());
        }
        
        // Sort by layer (ascending order: layer 1, then 2, etc.)
        std::sort(sortedWidgets.begin(), sortedWidgets.end(), 
                  [](const Widget* a, const Widget* b) {
                      return a->getLayer() < b->getLayer();
                  });
        
        // Render all widgets in layer order
        for (auto* widget : sortedWidgets) {
            widget->render(framebuffer_, fb_.width, fb_.height);
        }
        
        // ===== Draw mouse cursor with smoothing if using mouse =====
        if (useMouse_ && mouseInput_) {
            int cursorX, cursorY;
            mouseInput_->getCursorPosition(cursorX, cursorY);
            clampToInterfaceArea(cursorX, cursorY);
            drawCursor(framebuffer_, fb_.width, fb_.height, cursorX, cursorY);
        }
        
        // ===== FINAL: Blit to physical framebuffer =====
        fb_.blit(framebuffer_, fb_.width, fb_.height);
        fb_.update();
    }

    std::string readPreferredBluetoothDevice() const {
        const char* home = getenv("HOME");
        if (!home || home[0] == '\0') {
            return std::string();
        }
        const std::string filePath = std::string(home) + "/.cache/cdplayer/preferred_devices.json";
        std::ifstream file(filePath);
        if (!file.is_open()) {
            return std::string();
        }

        try {
            json data;
            file >> data;
            if (!data.is_object() || !data.contains("output") || !data["output"].is_string()) {
                return std::string();
            }
            return data["output"].get<std::string>();
        } catch (const json::exception&) {
            return std::string();
        }
    }

    bool writePreferredBluetoothDevice(const std::string& address) const {
        if (address.empty()) {
            return false;
        }

        const char* home = getenv("HOME");
        if (!home || home[0] == '\0') {
            return false;
        }

        const std::string cacheDir = std::string(home) + "/.cache/cdplayer";
        struct stat st = {};
        if (stat(cacheDir.c_str(), &st) != 0) {
            mkdir(cacheDir.c_str(), 0755);
        }

        const std::string filePath = cacheDir + "/preferred_devices.json";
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

        data["output"] = address;

        std::ofstream out(filePath, std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }

        out << data.dump(2);
        return true;
    }

    void saveLcdBackgrounds() {
        // Capturer les zones de fond sous lcd_top et lcd_bottom après le premier rendu du fond
        if (lcdTop_) {
            Widget::Rect rect = lcdTop_->getBounds();
            lcdTopBackgroundBackup_ = extractRegion(framebuffer_, fb_.width, fb_.height, rect);
        }
        if (lcdBottom_) {
            Widget::Rect rect = lcdBottom_->getBounds();
            lcdBottomBackgroundBackup_ = extractRegion(framebuffer_, fb_.width, fb_.height, rect);
        }
        if (coverArtDisplay_) {
            Widget::Rect rect = coverArtDisplay_->getBounds();
            coverArtBackgroundBackup_ = extractRegion(framebuffer_, fb_.width, fb_.height, rect);
        }
    }

    void restoreBackgroundRegion(const Image& img, int x, int y) {
        // Copier une Image vers le framebuffer à la position (x, y)
        if (img.w <= 0 || img.h <= 0 || img.bgra.empty()) return;
        const int stride = fb_.width * 4;
        for (int py = 0; py < img.h && (py + y) < fb_.height; ++py) {
            if (py + y < 0) continue;
            const unsigned char* src = &img.bgra[static_cast<size_t>(py) * img.w * 4];
            unsigned char* dst = &framebuffer_[static_cast<size_t>(py + y) * stride + x * 4];
            int copyWidth = std::min(img.w, fb_.width - x);
            if (copyWidth > 0) {
                std::memcpy(dst, src, static_cast<size_t>(copyWidth) * 4);
            }
        }
    }

    void hideLcdForPopup() {
        // Restaurer les zones de fond avant de masquer les widgets LCD
        if (lcdTop_ && lcdTopBackgroundBackup_.w > 0) {
            Widget::Rect rect = lcdTop_->getBounds();
            restoreBackgroundRegion(lcdTopBackgroundBackup_, rect.x, rect.y);
            lcdTop_->setVisible(false);
        }
        if (lcdBottom_ && lcdBottomBackgroundBackup_.w > 0) {
            Widget::Rect rect = lcdBottom_->getBounds();
            restoreBackgroundRegion(lcdBottomBackgroundBackup_, rect.x, rect.y);
            lcdBottom_->setVisible(false);
        }
        if (refletLcd_) {
            refletLcd_->setVisible(false);
        }
        lcdHiddenForPopup_ = true;
    }

    void triggerBluetoothOutputSelection() {
        stopBluetoothInputListening();
        if (bluetoothPopup_) {
            bluetoothPopup_->setPreferredDeviceAddress(readPreferredBluetoothDevice());
            hideLcdForPopup();
            bluetoothPopup_->showLoading();
            bluetoothPopup_->setVisible(true);
        }
        runtime_log::verboseEnvf("[LCDInterfacePlugin] Bluetooth popup scan request: OUTPUT (command=%c)\n",
                     btCmdScanOutput_);
        sendBluetoothCommand(btCmdScanOutput_);
        if (bluetoothButton_) {
            bluetoothButton_->setState(false);
        }
        bluetoothWasOn_ = false;
    }

    void triggerBluetoothInputSelection() {
        startBluetoothInputListening();
        ignoreBluetoothReleaseAfterLongPress_ = true;
        if (bluetoothPopup_ && bluetoothPopup_->isVisible()) {
            bluetoothPopup_->setVisible(false);
        }
        if (bluetoothPinPopup_) {
            hideLcdForPopup();
            bluetoothPinPopup_->show();
        }
        if (isRuntimeVerbose()) {
            runtime_log::verbosef(true,
                                  "[LCDInterfacePlugin] Bluetooth passive input listening request (command=%c)\n",
                                  btCmdScanInput_);
        }
        sendBluetoothCommand(btCmdScanInput_);
        if (bluetoothButton_) {
            bluetoothButton_->setState(false);
        }
        bluetoothWasOn_ = false;
    }

    void handleBluetoothButtonRelease() {
        if (!bluetoothButton_) {
            return;
        }

        if (ignoreBluetoothReleaseAfterLongPress_) {
            ignoreBluetoothReleaseAfterLongPress_ = false;
            return;
        }

        // Long-press flow already active (input listening):
        // second click during listening: stop listening and force button OFF.
        if (bluetoothInputListening_) {
            stopBluetoothInputListening();
            if (bluetoothButton_) {
                bluetoothButton_->setState(false);
            }
            bluetoothWasOn_ = false;
            return;
        }

        const bool toggledOn = bluetoothButton_->getState();
        bluetoothButton_->setState(false);
        bluetoothWasOn_ = false;

        if (!toggledOn) {
            return;
        }

        triggerBluetoothOutputSelection();
    }

    void startBluetoothInputListening() {
        bluetoothInputListening_ = true;
        bluetoothBlinkStateOn_ = true;
        bluetoothBlinkElapsed_ = 0.0f;
        bluetoothInputListenDeadline_ = std::chrono::steady_clock::now() +
                                       std::chrono::milliseconds(kBtPopupWaitingTimeoutMs);
        if (bluetoothButton_) {
            bluetoothButton_->setState(true);
        }
        bluetoothWasOn_ = false;
    }

    void stopBluetoothInputListening() {
        bluetoothInputListening_ = false;
        bluetoothBlinkElapsed_ = 0.0f;
        bluetoothInputListenDeadline_ = std::chrono::steady_clock::time_point();
    }

    bool writeBluetoothInputPinToCache(const std::string& pinCode) const {
        if (pinCode.size() != 6) {
            return false;
        }

        for (char c : pinCode) {
            if (!std::isdigit(static_cast<unsigned char>(c))) {
                return false;
            }
        }

        const char* home = getenv("HOME");
        if (!home || home[0] == '\0') {
            return false;
        }

        const std::string cacheDir = std::string(home) + "/.cache/cdplayer";
        struct stat st = {};
        if (stat(cacheDir.c_str(), &st) != 0) {
            mkdir(cacheDir.c_str(), 0755);
        }

        const std::string filePath = std::string(home) + kBluetoothInputPinFile;
        std::ofstream out(filePath, std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }

        out << pinCode;
        return true;
    }

    void handleBluetoothInputPinSubmitted(const std::string& pinCode) {
        if (!writeBluetoothInputPinToCache(pinCode)) {
            runtime_log::errorf("[LCDInterfacePlugin] Failed to persist bluetooth input PIN");
            return;
        }

        if (isRuntimeVerbose()) {
            runtime_log::verbosef(true,
                                  "[LCDInterfacePlugin] Bluetooth input PIN captured (len=%zu)\n",
                                  pinCode.size());
        }
        sendBluetoothCommand(btCmdInputPinSubmit_);

        if (bluetoothPinPopup_) {
            bluetoothPinPopup_->hide();
        }
    }

    void applyBluetoothButtonStateAfterInputFailure() {
        stopBluetoothInputListening();
        const bool keepOn = bluetoothAnyDeviceConnected_ || preferredOutputConnectionSucceeded_;
        if (bluetoothButton_) {
            bluetoothButton_->setState(keepOn);
        }
        bluetoothWasOn_ = keepOn;
    }

    bool pollDebugKey(char& out) {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(STDIN_FILENO, &set);
        timeval tv{0, 0};
        const int ready = select(STDIN_FILENO + 1, &set, nullptr, nullptr, &tv);
        if (ready <= 0 || !FD_ISSET(STDIN_FILENO, &set)) {
            return false;
        }
        unsigned char ch = 0;
        const ssize_t n = read(STDIN_FILENO, &ch, 1);
        if (n <= 0) {
            return false;
        }
        if (ch == '\n' || ch == '\r') {
            return false;
        }
        out = static_cast<char>(ch);
        return true;
    }

    Image extractRegion(const std::vector<unsigned char>& fb, int fbW, int fbH, const Widget::Rect& rect) {
        Image out;
        int w = std::max(0, std::min(rect.w, fbW - rect.x));
        int h = std::max(0, std::min(rect.h, fbH - rect.y));
        out.w = w;
        out.h = h;
        out.bgra.resize(static_cast<size_t>(w) * h * 4, 0);
        if (w <= 0 || h <= 0) return out;
        const int stride = fbW * 4;
        for (int y = 0; y < h; ++y) {
            int srcY = rect.y + y;
            if (srcY < 0 || srcY >= fbH) continue;
            const unsigned char* src = &fb[static_cast<size_t>(srcY) * stride + rect.x * 4];
            unsigned char* dst = &out.bgra[static_cast<size_t>(y) * w * 4];
            std::memcpy(dst, src, static_cast<size_t>(w) * 4);
        }
        return out;
    }
    
    Widget::Rect getPopupRectFromJson(const std::string& popupName, const Widget::Rect& fallback) {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            return fallback;
        }

        try {
            json j = json::parse(content);
            if (!j.contains("popups") || !j["popups"].is_array()) {
                return fallback;
            }

            for (const auto& popup : j["popups"]) {
                if (popup.value("name", "") != popupName) {
                    continue;
                }

                Widget::Rect rect = fallback;
                rect.x += offset_x_;
                rect.y += offset_y_;
                if (popup.contains("top_left") && popup["top_left"].is_array() && popup["top_left"].size() >= 2) {
                    rect.x = popup["top_left"][0].get<int>() + offset_x_;
                    rect.y = popup["top_left"][1].get<int>() + offset_y_;
                }
                rect.w = popup.value("display_width", rect.w);
                rect.h = popup.value("display_height", rect.h);
                return rect;
            }
        } catch (const json::exception&) {
            return fallback;
        }

        return fallback;
    }

    int getPopupLayerFromJson(const std::string& popupName, int fallback) {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            return fallback;
        }

        try {
            json j = json::parse(content);
            if (!j.contains("popups") || !j["popups"].is_array()) {
                return fallback;
            }

            for (const auto& popup : j["popups"]) {
                if (popup.value("name", "") != popupName) {
                    continue;
                }
                return popup.value("layer", fallback);
            }
        } catch (const json::exception&) {
            return fallback;
        }

        return fallback;
    }

    std::string getPopupImageFromJson(const std::string& popupName) {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            return std::string();
        }

        try {
            json j = json::parse(content);
            if (!j.contains("popups") || !j["popups"].is_array()) {
                return std::string();
            }

            for (const auto& popup : j["popups"]) {
                if (popup.value("name", "") != popupName) {
                    continue;
                }
                return popup.value("image", std::string());
            }
        } catch (const json::exception&) {
            return std::string();
        }

        return std::string();
    }

    std::pair<std::vector<BluetoothPopupWindow::MessageLine>, float>
    getPopupMessageLayoutFromJson(const std::string& popupName) {
        std::string content = ResourceLoader::getFileString("ressources/ressources.json");
        if (content.empty()) {
            return {{}, 1.0f};
        }

        try {
            json j = json::parse(content);
            if (!j.contains("popups") || !j["popups"].is_array()) {
                return {{}, 1.0f};
            }

            for (const auto& popup : j["popups"]) {
                if (popup.value("name", "") != popupName) {
                    continue;
                }

                std::vector<BluetoothPopupWindow::MessageLine> lines;
                for (int i = 1; i <= 5; ++i) {
                    const std::string key = "msg" + std::to_string(i) + "_top_left";
                    if (!popup.contains(key) || !popup[key].is_array() || popup[key].size() < 2) {
                        break;
                    }
                    BluetoothPopupWindow::MessageLine line;
                    line.x = popup[key][0].get<int>() + offset_x_;
                    line.y = popup[key][1].get<int>() + offset_y_;
                    lines.push_back(line);
                }

                float zoom = popup.value("msg_zoom", 1.0f);
                return {lines, zoom};
            }
        } catch (const json::exception&) {
            return {{}, 1.0f};
        }

        return {{}, 1.0f};
    }

    IPlayerEngine* engine_;
    DisplayBackend fb_;
    TouchscreenUSB touch_;
    std::unique_ptr<MouseInputV2> mouseInput_;  // Système multi-thread avec curseur lissé et support complet
    bool forceMouse_{false};
    bool useMouse_{false};
    bool mouseDown_{false};
    int mouseX_{0};
    int mouseY_{0};
    Widget* lastTouchedWidget_{nullptr};
    
    int width_;
    int height_;
    int offset_x_{0};  // Offset to center CD player on screen
    int offset_y_{0};  // Offset to center CD player on screen
    std::vector<std::unique_ptr<Widget>> widgets_;
    
    InteractiveButtonWithBase* powerButton_;
    InteractiveButtonWithBase* playButton_;
    InteractiveButtonWithBase* bluetoothButton_;
    BluetoothPopupWindow* bluetoothPopup_;
    BluetoothPinPopupWindow* bluetoothPinPopup_;
    IRLearningPopupWindow* irLearningPopup_;
    MatrixTextDisplay* lcdTop_;
    EqualizerDisplay* lcdBottom_;
    CoverArtDisplay* coverArtDisplay_;
    Widget* refletLcd_;
    
    // Spectrum analyzer for LCD display
    std::shared_ptr<SpectrumLCDAdapter> spectrum_adapter_;

    bool powerOffCountdownActive_;
    int powerOffCountdownMs_;
    int eqUpdateCounter_;
    float eqAccumulator_{0.0f};
    const float eqRenderInterval_{0.05f};
    int eqColumns_{14};
    int eqRectangles_{12};
    bool eqStereo_{false};

    bool lcdHiddenForPopup_{false};
    bool bluetoothWasOn_{false};
    bool bluetoothInputListening_{false};
    bool bluetoothBlinkStateOn_{false};
    bool ignoreBluetoothReleaseAfterLongPress_{false};
    float bluetoothBlinkElapsed_{0.0f};
    std::chrono::steady_clock::time_point bluetoothInputListenDeadline_{};
    bool bluetoothAnyDeviceConnected_{false};
    bool preferredOutputConnectionSucceeded_{false};
    bool debugLcdHidden_{false};
    Image lcdTopBackgroundBackup_;
    Image lcdBottomBackgroundBackup_;
    Image coverArtBackgroundBackup_;

    // Thread-safe bluetooth event queue (handlePlayerEvent runs on engine thread)
    std::atomic<bool> bluetoothDeviceListPending_{false};
    std::atomic<bool> bluetoothConnectedPending_{false};
    std::atomic<bool> bluetoothDisconnectedPending_{false};
    std::atomic<bool> bluetoothConnectFailedPending_{false};
    std::mutex bluetoothDevicesMutex_;
    std::vector<BluetoothPopupWindow::BluetoothDeviceItem> pendingBluetoothDevices_;
    std::string pendingBluetoothConnectedAddress_;
    std::string pendingBluetoothDisconnectedReason_;

    std::mutex playerEventsMutex_;
    std::deque<PlayerEvent> pendingPlayerEvents_;

    char btCmdToggle_{kBtCmdToggleDefault};
    char btCmdScanInput_{kBtCmdScanInputDefault};
    char btCmdScanOutput_{kBtCmdScanOutputDefault};
    char btCmdCancelSelection_{kBtCmdCancelSelectionDefault};
    char btCmdSelectBase_{kBtCmdSelectBaseDefault};
    char btCmdInputPinSubmit_{kBtCmdInputPinSubmitDefault};
    int btCmdMaxSelectable_{kBtCmdMaxSelectableDefault};

    int cdTrackCount_;
    int currentTrack_;
    std::string coverArtPath_;  // Path to loaded cover art image

    struct JpegErrorManager {
        jpeg_error_mgr pub;
        jmp_buf setjmp_buffer;
    };

    static void jpegErrorExit(j_common_ptr cinfo) {
        JpegErrorManager* err = reinterpret_cast<JpegErrorManager*>(cinfo->err);
        longjmp(err->setjmp_buffer, 1);
    }

    static Image loadJPEGImage(const std::string& imagePath) {
        Image img;
        FILE* infile = fopen(imagePath.c_str(), "rb");
        if (!infile) {
            return img;
        }

        jpeg_decompress_struct cinfo;
        JpegErrorManager jerr;
        cinfo.err = jpeg_std_error(&jerr.pub);
        jerr.pub.error_exit = jpegErrorExit;
        if (setjmp(jerr.setjmp_buffer)) {
            jpeg_destroy_decompress(&cinfo);
            fclose(infile);
            return img;
        }

        jpeg_create_decompress(&cinfo);
        jpeg_stdio_src(&cinfo, infile);
        jpeg_read_header(&cinfo, TRUE);
        jpeg_start_decompress(&cinfo);

        const int width = static_cast<int>(cinfo.output_width);
        const int height = static_cast<int>(cinfo.output_height);
        const int comps = static_cast<int>(cinfo.output_components);
        if (width <= 0 || height <= 0) {
            jpeg_finish_decompress(&cinfo);
            jpeg_destroy_decompress(&cinfo);
            fclose(infile);
            return img;
        }

        img.w = width;
        img.h = height;
        img.bgra.resize(static_cast<size_t>(width) * height * 4);

        JSAMPARRAY buffer = (*cinfo.mem->alloc_sarray)(
            reinterpret_cast<j_common_ptr>(&cinfo), JPOOL_IMAGE, width * comps, 1);

        int row = 0;
        while (cinfo.output_scanline < cinfo.output_height) {
            jpeg_read_scanlines(&cinfo, buffer, 1);
            unsigned char* src = buffer[0];
            for (int x = 0; x < width; ++x) {
                unsigned char r = 0, g = 0, b = 0;
                if (comps == 3) {
                    r = src[x * 3 + 0];
                    g = src[x * 3 + 1];
                    b = src[x * 3 + 2];
                } else if (comps == 1) {
                    r = g = b = src[x];
                } else if (comps >= 3) {
                    r = src[x * comps + 0];
                    g = src[x * comps + 1];
                    b = src[x * comps + 2];
                }

                const int dstIdx = (row * width + x) * 4;
                img.bgra[dstIdx + 0] = b;
                img.bgra[dstIdx + 1] = g;
                img.bgra[dstIdx + 2] = r;
                img.bgra[dstIdx + 3] = 255;
            }
            ++row;
        }

        jpeg_finish_decompress(&cinfo);
        jpeg_destroy_decompress(&cinfo);
        fclose(infile);
        return img;
    }

    static std::string detectImageFormatFromFile(const std::string& imagePath) {
        unsigned char header[12] = {0};
        std::ifstream file(imagePath, std::ios::binary);
        if (file) {
            file.read(reinterpret_cast<char*>(header), sizeof(header));
        }

        if (header[0] == 0x89 && header[1] == 0x50 && header[2] == 0x4E && header[3] == 0x47) {
            return "png";
        }
        if (header[0] == 0xFF && header[1] == 0xD8 && header[2] == 0xFF) {
            return "jpg";
        }

        std::string lowerPath = imagePath;
        std::transform(lowerPath.begin(), lowerPath.end(), lowerPath.begin(), ::tolower);
        if (lowerPath.find(".png") != std::string::npos) return "png";
        if (lowerPath.find(".jpg") != std::string::npos || lowerPath.find(".jpeg") != std::string::npos) return "jpg";
        return "";
    }

    static Image loadImageByFormat(const std::string& imagePath, const std::string& format) {
        if (format == "png") {
            return PNGLoader::loadPNG(imagePath);
        }
        if (format == "jpg") {
            return loadJPEGImage(imagePath);
        }
        return Image{};
    }
    
    void loadCoverArt(const std::string& imagePath) {
        if (!coverArtDisplay_) return;
        
        try {
            const std::string format = detectImageFormatFromFile(imagePath);
            Image coverImage = loadImageByFormat(imagePath, format);
            if (coverImage.w <= 0 || coverImage.h <= 0 || coverImage.bgra.empty()) {
                coverArtDisplay_->clearCoverImage();
                return;
            }
            
            // Verify image is reasonable size
            if (coverImage.w > 0 && coverImage.h > 0 && coverImage.bgra.size() > 0) {
                // Get the zoom factor for cover_art widget
                float zoomFactor = getZoomFactor("cover_art");
                
                // Get widget bounds from spec
                const WidgetData* coverSpec = findWidgetSpec("cover_art");
                if (coverSpec) {
                    // Calculate target size considering zoom factor
                    int widgetWidth = coverSpec->rect.w;
                    int widgetHeight = coverSpec->rect.h;
                    int zoomedWidth = static_cast<int>(widgetWidth * zoomFactor);
                    int zoomedHeight = static_cast<int>(widgetHeight * zoomFactor);
                    
                    // Calculate aspect ratio preserving dimensions
                    float scaleW = static_cast<float>(zoomedWidth) / coverImage.w;
                    float scaleH = static_cast<float>(zoomedHeight) / coverImage.h;
                    float scale = std::min(scaleW, scaleH);
                    
                    int targetWidth = std::max(1, static_cast<int>(coverImage.w * scale));
                    int targetHeight = std::max(1, static_cast<int>(coverImage.h * scale));
                    
                    // Resize the image to the target dimensions
                    if (targetWidth != coverImage.w || targetHeight != coverImage.h) {
                        Image resizedCover = CoverArtDisplay::resizeImageBilinear(coverImage, targetWidth, targetHeight);
                        coverArtDisplay_->setCoverImage(resizedCover);
                    } else {
                        coverArtDisplay_->setCoverImage(coverImage);
                    }
                } else {
                    // Fallback if spec not found
                    coverArtDisplay_->setCoverImage(coverImage);
                }
                coverArtPath_ = imagePath;
                render();
            }
        } catch (const std::exception& e) {
            coverArtDisplay_->clearCoverImage();
        }
    }
    
    void clearCoverArt() {
        if (coverArtDisplay_) {
            coverArtDisplay_->clearCoverImage();
            coverArtPath_.clear();
            render();
        }
    }
    
    std::string formatTrackInfo(int track) const {
        if (cdTrackCount_ <= 0 || track <= 0) {
            return "TRACK --";
        }
        int total = cdTrackCount_;
        int durationSec = 0;
        if (track - 1 >= 0 && track - 1 < static_cast<int>(trackDurations_.size())) {
            durationSec = trackDurations_[track - 1];
        }
        int minutes = durationSec / 60;
        int seconds = durationSec % 60;
        
        // If we have track title from MusicBrainz, use it
        std::string trackTitle = "";
        if (track - 1 >= 0 && track - 1 < static_cast<int>(trackTitles_.size())) {
            trackTitle = trackTitles_[track - 1];
            // Truncate if too long for display
            if (trackTitle.length() > 20) {
                trackTitle = trackTitle.substr(0, 17) + "...";
            }
        }
        
        char buf[64];
        if (!trackTitle.empty()) {
            snprintf(buf, sizeof(buf), "%d/%d %s %d:%02d", track, total, trackTitle.c_str(), minutes, seconds);
        } else {
            snprintf(buf, sizeof(buf), "TRACK %d/%d - %d:%02d", track, total, minutes, seconds);
        }
        return std::string(buf);
    }

    bool sendBluetoothSelectionCommand(int deviceIndex) {
        if (!engine_ || deviceIndex < 0 || deviceIndex >= btCmdMaxSelectable_) {
            return false;
        }
        const char cmd = static_cast<char>(btCmdSelectBase_ + deviceIndex);
        engine_->executeCommand(cmd);
        return true;
    }

    void handleBluetoothDeviceSelection([[maybe_unused]] int deviceIndex) {
        if (!bluetoothPopup_) return;

        auto& devices = bluetoothPopup_->getDevices();
        if (deviceIndex < 0 || deviceIndex >= static_cast<int>(devices.size())) {
            bluetoothPopup_->setVisible(false);
            return;
        }

        const bool wasOn = bluetoothButton_ ? bluetoothButton_->getState() : false;

        if (bluetoothPopup_->isCancelSelection(deviceIndex)) {
            bluetoothPopup_->setVisible(false);
            if (bluetoothButton_) {
                bluetoothButton_->setState(false);
            }
            sendBluetoothCommand(btCmdCancelSelection_);
            bluetoothWasOn_ = false;
            return;
        }

        if (bluetoothButton_) {
            bluetoothButton_->setState(true);
        }
        if (!sendBluetoothSelectionCommand(deviceIndex)) {
            bluetoothPopup_->setVisible(false);
            if (!wasOn && engine_ && bluetoothButton_) {
                bluetoothButton_->setState(false);
            }
            bluetoothWasOn_ = false;
            return;
        }
        bluetoothWasOn_ = true;

        bluetoothPopup_->showLoading();
        bluetoothPopup_->setVisible(true);
        hideLcdForPopup();
    }
};

// Plugin factory functions
DECLARE_PLUGIN(LCDInterfacePlugin)
