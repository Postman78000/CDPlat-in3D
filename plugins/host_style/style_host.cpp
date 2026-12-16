// Hôte de l'interface unifiée : une fenêtre SDL, les trois appareils, et un style qui les dessine.
// Aucune règle d'appareil ici : l'état passe par les adaptateurs, les appuis repartent en commandes
#include "plugins/common/bluetooth/bluetooth_picker.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/host/source_switcher.h"
#include "plugins/common/image_convert.h"
#include "plugins/common/ui_pack/delays.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_support.h"
#include "style/adaptateurs/cd_adapter.h"
#include "style/adaptateurs/radio_adapter.h"
#include "style/adaptateurs/usb_adapter.h"
#include "style/moteur/view.h"
#include "radio/radio_engine.h"
#include "radio/radio_setup.h"
#include "usb/ui/usb_controller.h"
#include "usb/ui/usb_setup.h"

#include "core/platform.h"
#include "core/platform_paths.h"
#include "core/plugin_interface.h"
#include "gles_core/keymap.h"
#include "src/runtime_log.h"

#include <SDL3/SDL.h>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include "style/adaptateurs/eq_window.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <sstream>

namespace {

namespace fs = std::filesystem;
using namespace cdpstyle;
using Clock = std::chrono::steady_clock;

constexpr const char* kVersion = "3.0.0";
constexpr int kSpectrumBars = 36;
constexpr int kFrameMs = 33;

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

void report(const std::string& message) {
    runtime_log::errorf("[Style] %s", message.c_str());
    std::fprintf(stderr, "[Style] %s\n", message.c_str());
}

void toPercent(std::vector<int>& levels, int maximum) {
    for (int& level : levels) {
        level = level * 100 / std::max(1, maximum);
    }
}

// Image encodée (PNG, JPEG, WebP) vers des pixels, une seule fois par image
class Decoder {
public:
    Picture decode(const std::string& bytes, const std::string& origin) {
        if (bytes != source_) {
            source_ = bytes;
            picture_ = {};
            const std::string png = cdpui::isWebp(bytes) ? cdpui::webpToPng(bytes) : bytes;
            int w = 0, h = 0, channels = 0;
            unsigned char* pixels = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(png.data()),
                                                          static_cast<int>(png.size()), &w, &h, &channels, 4);
            if (pixels) {
                picture_.rgba = std::make_shared<const std::vector<uint8_t>>(pixels, pixels + size_t(w) * h * 4);
                picture_.width = w;
                picture_.height = h;
                picture_.origin = origin;
                stbi_image_free(pixels);
            }
        }
        return picture_;
    }

private:
    std::string source_;
    Picture picture_;
};

class Source : public cdphost::IAppliance {
public:
    virtual void tick(Clock::time_point now) = 0;
    virtual ScreenState state() = 0;
    virtual void send(const Command& command, const ScreenState& state) = 0;
    virtual void key(const std::string& name, bool ctrl, bool shift) = 0;
    virtual bool quitRequested() const = 0;
};

using Switch = std::function<void(const std::string&)>;

class CdSource : public Source {
public:
    explicit CdSource(IPlayerEngine& engine) : engine_(engine) {}
    ~CdSource() override {
        if (cover_) {
            cover_->stop();
        }
    }

    bool load(const fs::path& layoutFile, Switch requestSwitch, std::string& error) {
        cdpui::LayoutModel layout;
        if (!cdpui::LayoutModel::parse(cdpui::readTextFile(layoutFile), layout)) {
            error = "mise en page du lecteur de CD illisible";
            return false;
        }
        cover_ = std::make_unique<cdpui::CoverArtService>([this](const std::string& image) {
            std::lock_guard<std::mutex> lock(coverMutex_);
            coverBytes_ = image;
        });
        cdpui::UiHooks hooks;
        hooks.savePin = cdpui::saveInputPin;
        hooks.preferredBluetoothAddress = cdpui::preferredOutputDevice;
        hooks.requestCover = [this](const std::string& id, const std::string& artist, const std::string& album) {
            cover_->request(id, artist, album);
        };
        hooks.clearCover = [this] { cover_->clear(); };
        hooks.log = [](const std::string& message) { report(message); };
        hooks.switchSource = std::move(requestSwitch);
        hooks.systemVolume = cdp::deviceVolume();
        controller_ = std::make_unique<cdpui::UiController>(engine_, std::move(layout), std::move(hooks));
        return true;
    }

    // Les événements du moteur ne sont reçus qu'une fois la fenêtre prête
    void connect() {
        engine_.configureSpectrum(kSpectrumBars, false, 100);
        cdpbt::Hub::instance().bind(&engine_);
        cdpbt::Hub::instance().setPreferredOutput(cdpui::preferredOutputDevice);
        engine_.setEventCallback([this](const PlayerEvent& event) {
            controller_->enqueueEvent(event);
            cdpbt::Hub::instance().publish(event);
        });
    }

    std::string id() const override { return "cd"; }
    bool isOn() const override { return controller_->isOn(); }
    void activate() override { controller_->switchOn(); }
    void deactivate() override { controller_->switchOff(); }
    void tick(Clock::time_point now) override { controller_->tick(now); }
    ScreenState state() override {
        CdExtras extras;
        const cdpui::CdDisc disc = controller_->disc();
        if (disc.playing) {
            extras.spectrum = engine_.getSpectrumLevels();
        }
        {
            std::lock_guard<std::mutex> lock(coverMutex_);
            extras.cover = decoder_.decode(coverBytes_, "base");
        }
        return cdState(controller_->viewModel(), disc, extras);
    }
    void send(const Command& command, const ScreenState& state) override {
        for (const cdpui::UiInput& input : cdInputs(command, state)) {
            controller_->enqueueInput(input);
        }
    }
    void key(const std::string& name, bool ctrl, bool) override {
        controller_->enqueueInput({cdpui::UiInput::Type::Key, name, 0, ctrl});
    }
    bool quitRequested() const override { return controller_->quitRequested(); }

private:
    IPlayerEngine& engine_;
    std::unique_ptr<cdpui::UiController> controller_;
    std::unique_ptr<cdpui::CoverArtService> cover_;
    std::mutex coverMutex_;
    std::string coverBytes_;
    Decoder decoder_;
};

class RadioSource : public Source {
public:
    RadioSource(const webradio::RadioSetup& setup, Switch requestSwitch) {
        engine_ = webradio::makeRadioEngine(setup);
        webradio::RadioHooks hooks;
        hooks.switchSource = std::move(requestSwitch);
        hooks.systemVolume = cdp::deviceVolume();
        controller_ = std::make_unique<webradio::RadioUiController>(
            *engine_, webradio::RadioSettings{setup.choices.country}, std::move(hooks));
    }
    ~RadioSource() override {
        controller_.reset();
        engine_.reset();
    }

    std::string id() const override { return "radio"; }
    bool isOn() const override { return controller_->isOn(); }
    void activate() override { controller_->powerOn(true); }
    void deactivate() override {
        controller_->powerOff();
        if (!engine_->release(3000)) {
            report("tuner : sortie audio non libérée à temps");
        }
    }
    void tick(Clock::time_point now) override { controller_->tick(now); }
    ScreenState state() override {
        const webradio::RadioView view = controller_->view();
        ScreenState state = radioState(view);
        toPercent(state.spectrum, webradio::RadioEngine::Options{}.spectrumLevels);
        if (!view.logo.empty()) {
            state.cover = decoder_.decode(view.logo, "station");
        }
        return state;
    }
    void send(const Command& command, const ScreenState& state) override {
        for (const webradio::RadioInput& input : radioInputs(command, state)) {
            controller_->enqueueInput(input);
        }
    }
    void key(const std::string& name, bool ctrl, bool shift) override {
        webradio::RadioInput input;
        input.type = webradio::RadioInput::Type::Key;
        input.text = name;
        input.ctrl = ctrl;
        input.shift = shift;
        controller_->enqueueInput(input);
    }
    bool quitRequested() const override { return controller_->quitRequested(); }

private:

    std::unique_ptr<webradio::RadioEngine> engine_;
    std::unique_ptr<webradio::RadioUiController> controller_;
    Decoder decoder_;
};

class UsbSource : public Source {
public:
    bool load(Switch requestSwitch, std::string& error) {
        runtime_ = cdpusb::UsbRuntime::create(error);
        if (!runtime_) {
            return false;
        }
        cdpusb::UsbHooks hooks;
        hooks.switchTo = std::move(requestSwitch);
        runtime_->start(std::move(hooks));
        return true;
    }

    std::string id() const override { return "usb"; }
    bool isOn() const override { return runtime_->controller().isOn(); }
    void activate() override { runtime_->controller().powerOn(true); }
    void deactivate() override { runtime_->controller().powerOff(); }
    void tick(Clock::time_point now) override { runtime_->controller().tick(now); }
    ScreenState state() override {
        ScreenState state = usbState(runtime_->controller().view());
        toPercent(state.spectrum, cdpusb::UsbController::kSpectrumRows);
        return state;
    }
    void send(const Command& command, const ScreenState& state) override {
        for (const cdpusb::UsbInput& input : usbInputs(command, state)) {
            runtime_->controller().enqueueInput(input);
        }
    }
    void key(const std::string& name, bool ctrl, bool shift) override {
        runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, name, 0, ctrl, shift});
    }
    bool quitRequested() const override { return runtime_->controller().quitRequested(); }

private:
    std::unique_ptr<cdpusb::UsbRuntime> runtime_;
};

// Ce qui décide d'un nouveau dessin
std::string signature(const ScreenState& s) {
    std::ostringstream out;
    for (const auto& [name, value] : s.fields) {
        out << name << '=';
        std::visit([&out](const auto& v) { out << v; }, value);
        out << ';';
    }
    for (const auto& [name, command] : s.commands) {
        out << command.available << command.active << command.blinking;
    }
    for (const auto* items : {&s.list, &s.memories}) {
        for (const ListItem& item : *items) {
            out << item.number << item.text << item.detail << item.current;
        }
    }
    for (int level : s.spectrum) {
        out << level << ',';
    }
    out << static_cast<const void*>(s.cover.rgba ? s.cover.rgba->data() : nullptr);
    const Window& window = s.window;
    out << static_cast<int>(window.kind) << window.title << window.input << window.selected << window.loading
        << window.confirm << window.enabled << window.choices.size();
    for (int level : window.levels) {
        out << level << ',';
    }
    for (const std::string& line : window.lines) {
        out << line;
    }
    for (const ListItem& item : window.items) {
        out << item.text << item.detail << item.current;
    }
    return out.str();
}

class StyleInterfacePlugin : public IInterfacePlugin {
public:
    ~StyleInterfacePlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        const std::string chosen = environment("CDPLAT_IN3D_STYLE_DIR");
        const fs::path directory = chosen.empty() ? cdp::executableDir() / "styles" / "champagne"
                                                  : cdp::pathFromUtf8(chosen);
        std::vector<std::string> errors;
        if (!loadStyle(cdp::pathToUtf8(directory), style_, errors)) {
            for (const std::string& error : errors) {
                report(error);
            }
            return false;
        }
        // Données communes à tous les styles, installées à côté d'eux
        engine_ = engine;
        // Réglages de chaque appareil appliqués dès le démarrage
        for (const cdp::EqDevice device : {cdp::EqDevice::Cd, cdp::EqDevice::Tuner, cdp::EqDevice::Usb}) {
            cdp::syncEqualizerFromDisk(device);
        }
        sendCdEqualizer();
        const fs::path common = cdp::executableDir() / "styles" / "commun";
        installMessages(common / "messages");
        const Switch requestSwitch = [this](const std::string& target) { switchTarget_ = target; };

        std::string error;
        auto cd = std::make_unique<CdSource>(*engine);
        if (!cd->load(common / "cd.json", requestSwitch, error)) {
            report(error);
            return false;
        }
        cd_ = cd.get();
        sources_.push_back(std::move(cd));
        sources_.push_back(std::make_unique<RadioSource>(
            webradio::loadRadioSetup(cdp::executableDir(), "", ""), requestSwitch));
        auto usb = std::make_unique<UsbSource>();
        if (usb->load(requestSwitch, error)) {
            sources_.push_back(std::move(usb));
        } else {
            report("lecteur USB : " + error);
        }

        if (!openWindow()) {
            return false;
        }
        cd_->connect();
        const std::string stateDir = environment("CDPLAT_IN3D_STATE_DIR");
        std::vector<cdphost::IAppliance*> appliances;
        for (const auto& source : sources_) {
            appliances.push_back(source.get());
        }
        switcher_ = std::make_unique<cdphost::SourceSwitcher>(
            appliances, (stateDir.empty() ? cdp::cacheDir() : cdp::pathFromUtf8(stateDir)) / "source.json",
            environment("CDPLAT_IN3D_SOURCE"));
        running_ = true;
        return true;
    }

    // Tout se passe sur le thread principal : la fenêtre et les appareils
    void update(float) override {}
    bool wantsMainThread() const override { return true; }

    int runMainThread() override {
        const std::string capture = environment("CDPLAT_IN3D_SCREENSHOT");
        const auto started = Clock::now();
        std::string drawn;
        double drawTime = 0;
        int frames = 0;
        while (running_) {
            SDL_Event event;
            if (SDL_WaitEventTimeout(&event, kFrameMs)) {
                do {
                    handle(event);
                } while (SDL_PollEvent(&event));
            }
            const auto now = Clock::now();
            for (const auto& source : sources_) {
                source->tick(now);
            }
            if (active().quitRequested()) {
                break;
            }
            if (!switchTarget_.empty()) {
                const std::string target = std::move(switchTarget_);
                switchTarget_.clear();
                if (target == "eq") {
                    // Touche EQ : la fenêtre de l'égaliseur, pour le seul appareil affiché
                    const std::string id = active().id();
                    eq_.open(id == "radio" ? cdp::EqDevice::Tuner
                             : id == "usb" ? cdp::EqDevice::Usb
                                           : cdp::EqDevice::Cd);
                    redraw_ = true;
                    continue;
                }
                eq_.close();
                // Appareil éteint : on change seulement de façade
                if (switcher_->requestSwitch(target)) {
                    switcher_->finishSwitch();
                } else {
                    switcher_->select(target);
                }
                redraw_ = true;
            }
            int w = 0, h = 0;
            SDL_GetWindowSizeInPixels(window_, &w, &h);
            if (w <= 0 || h <= 0) {
                continue;
            }
            if (w != canvas_.width() || h != canvas_.height()) {
                canvas_.resize(w, h);
                view_->resize(w, h);
                redraw_ = true;
            }
            state_ = active().state();
            if (eq_.isOpen() && !active().isOn()) {
                eq_.close();
            }
            // La fenêtre de l'appareil (code, message) passe devant l'égaliseur
            if (state_.window.kind == WindowKind::None) {
                state_.window = eq_.window(now);
            }
            std::string next = signature(state_);
            if (redraw_ || dirty_ || next != drawn) {
                const auto before = Clock::now();
                if (redraw_) {
                    view_->invalidate();
                }
                present(view_->update(canvas_, state_));
                drawTime += std::chrono::duration<double, std::milli>(Clock::now() - before).count();
                ++frames;
                drawn = std::move(next);
                redraw_ = false;
                dirty_ = false;
            }
            if (!capture.empty() && now - started > std::chrono::seconds(3)) {
                stbi_write_png(capture.c_str(), canvas_.width(), canvas_.height(), 4,
                               canvas_.image().rgba.data(), canvas_.width() * 4);
                break;
            }
        }
        if (frames > 0) {
            std::fprintf(stderr, "[Style] %d dessins, %.1f ms en moyenne\n", frames, drawTime / frames);
        }
        running_ = false;
        return 0;
    }

    void requestStop() override { running_ = false; }

    void shutdown() override {
        running_ = false;
        switcher_.reset();
        sources_.clear();       // enregistre les reprises
        cd_ = nullptr;
        if (window_) {
            SDL_DestroyWindow(window_);
            window_ = nullptr;
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }

    bool isRunning() const override { return running_; }
    const char* getName() const override { return "Interface unifiee"; }
    const char* getVersion() const override { return kVersion; }

private:
    // Mêmes textes que l'interface 2D actuelle
    static void installMessages(const fs::path& directory) {
        std::vector<std::string> languages;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(directory, ec)) {
            if (entry.path().extension() == ".json") {
                languages.push_back(entry.path().stem().string());
            }
        }
        const std::string language = cdpack::chooseLanguage(languages, "fr");
        const auto read = [&](const std::string& code) {
            return cdpui::readTextFile(directory / (code + ".json"));
        };
        cdpack::installMessageSource(cdpack::makeJsonMessages(read(language), read("fr")));
    }

    bool openWindow() {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            report(std::string("SDL : ") + SDL_GetError());
            return false;
        }
        int w = 1440, h = 700;
        std::sscanf(environment("CDPLAT_IN3D_STYLE_SIZE").c_str(), "%dx%d", &w, &h);
        SDL_Rect usable{};
        if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable) && usable.w > 0) {
            const double fit = std::min({1.0, (usable.w - 40.0) / w, (usable.h - 60.0) / h});
            w = static_cast<int>(w * fit);
            h = static_cast<int>(h * fit);
        }
        window_ = SDL_CreateWindow("CDPlat-in3D", w, h, SDL_WINDOW_RESIZABLE);
        if (!window_) {
            report(std::string("fenêtre : ") + SDL_GetError());
            return false;
        }
        view_ = std::make_unique<View>(style_, environment("CDPLAT_IN3D_LANG") == "en" ? "en" : "fr");
        return true;
    }

    Source& active() const {
        const std::string id = switcher_->active().id();
        for (const auto& source : sources_) {
            if (source->id() == id) {
                return *source;
            }
        }
        return *sources_.front();
    }

    void send(const std::vector<Command>& commands) {
        for (const Command& command : commands) {
            if (equalizerShown()) {
                eq_.handle(command, Clock::now());
                sendCdEqualizer();
                dirty_ = true;
            } else {
                active().send(command, state_);
            }
        }
    }

    bool equalizerShown() const { return eq_.isOpen() && state_.window.kind == WindowKind::Equalizer; }

    // Le lecteur de CD a son propre moteur : ses réglages lui sont transmis quand ils changent
    void sendCdEqualizer() {
        const cdp::EqualizerSettings& settings = cdp::equalizerSettings(cdp::EqDevice::Cd);
        if (settings.version() != cdEqualizerSent_) {
            cdEqualizerSent_ = settings.version();
            const cdp::EqGains gains = settings.gains();
            engine_->setEqualizer(gains.data(), cdp::kEqBands, settings.enabled());
        }
    }

    void handle(const SDL_Event& event) {
        const float density = SDL_GetWindowPixelDensity(window_);
        switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running_ = false;
                break;
            case SDL_EVENT_WINDOW_EXPOSED:
                redraw_ = true;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    send(view_->press(event.button.x * density, event.button.y * density));
                    dirty_ = true;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    send(view_->release(event.button.x * density, event.button.y * density));
                    dirty_ = true;
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (event.motion.state & SDL_BUTTON_LMASK) {
                    send(view_->move(event.motion.x * density, event.motion.y * density));
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (event.wheel.y != 0) {
                    // Fenêtre ouverte : la molette parcourt sa liste
                    const bool open = state_.window.kind != WindowKind::None;
                    const int step = event.wheel.y > 0 ? 1 : -1;
                    send({Command{open ? "fenetre.defiler" : "volume.pas", Phase::Tap, open ? -step : step, {}}});
                }
                break;
            case SDL_EVENT_KEY_DOWN: {
                const std::string name = cdp3d::keyName(event.key.key);
                const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
                if (name.empty()) {
                    break;
                }
                if (equalizerShown() && !ctrl) {
                    eq_.key(name, Clock::now());     // le clavier reste à la fenêtre
                    sendCdEqualizer();
                    dirty_ = true;
                } else if (!event.key.repeat) {
                    active().key(name, ctrl, (event.key.mod & SDL_KMOD_SHIFT) != 0);
                }
                break;
            }
            default:
                break;
        }
    }

    // N'envoie à l'écran que les zones redessinées
    void present(const std::vector<IRect>& areas) {
        SDL_Surface* target = SDL_GetWindowSurface(window_);
        SDL_Surface* source = SDL_CreateSurfaceFrom(
            canvas_.width(), canvas_.height(), SDL_PIXELFORMAT_RGBA32,
            const_cast<uint8_t*>(canvas_.image().rgba.data()), canvas_.width() * 4);
        if (target && source && !areas.empty()) {
            SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_NONE);
            std::vector<SDL_Rect> rects;
            for (const IRect& area : areas) {
                const SDL_Rect rect{area.x, area.y, area.w, area.h};
                SDL_Rect place = rect;
                SDL_BlitSurface(source, &rect, target, &place);
                rects.push_back(rect);
            }
            SDL_UpdateWindowSurfaceRects(window_, rects.data(), static_cast<int>(rects.size()));
        }
        SDL_DestroySurface(source);
    }

    IPlayerEngine* engine_{nullptr};
    EqWindow eq_;
    unsigned cdEqualizerSent_{0};
    Style style_;
    std::unique_ptr<View> view_;
    Canvas canvas_;
    SDL_Window* window_{nullptr};
    std::vector<std::unique_ptr<Source>> sources_;
    CdSource* cd_{nullptr};
    std::unique_ptr<cdphost::SourceSwitcher> switcher_;
    ScreenState state_;
    std::string switchTarget_;
    bool redraw_{true};     // tout redessiner
    bool dirty_{false};     // comparer, même si l'état n'a pas changé
    std::atomic<bool> running_{false};
};

} // namespace

DECLARE_PLUGIN(StyleInterfacePlugin)
