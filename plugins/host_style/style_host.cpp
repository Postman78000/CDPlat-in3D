// Hôte de l'interface unifiée : une fenêtre SDL, les trois appareils, et un style qui les dessine.
// Aucune règle d'appareil ici : l'état passe par les adaptateurs, les appuis repartent en commandes
#include "plugins/common/bluetooth/bluetooth_picker.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/host/source_switcher.h"
#include "plugins/common/image_convert.h"
#include "plugins/common/ui_pack/delays.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "plugins/common/ui_support.h"
#include "style/adaptateurs/cd_adapter.h"
#include "style/adaptateurs/radio_adapter.h"
#include "style/adaptateurs/usb_adapter.h"
#include "style/moteur/view.h"
#include "radio/radio_engine.h"
#include "radio/radio_setup.h"
#include "radio/ui/vu_ballistics.h"
#include "usb/ui/usb_controller.h"
#include "usb/ui/usb_setup.h"

#include "core/audio_outputs.h"
#include "core/platform.h"
#include "core/platform_paths.h"
#include "core/plugin_interface.h"
#include "core/system_power.h"
#include "plugins/common/keymap.h"
#include "src/runtime_log.h"

#include <SDL3/SDL.h>
#include <nlohmann/json.hpp>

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
#include "style/adaptateurs/folder_window.h"
#include "style/adaptateurs/wifi_window.h"
#ifdef CDP_STYLE_CARROUSEL_3D
#include "style/sortie/carrousel_gles.h"
#endif
#ifdef CDP_STYLE_FRAMEBUFFER
#include "style/sortie/framebuffer.h"
#include <fcntl.h>
#include <unistd.h>
#endif

#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>

namespace {

namespace fs = std::filesystem;
using namespace cdpstyle;
using Clock = std::chrono::steady_clock;

constexpr const char* kVersion = "3.0.0";
constexpr int kSpectrumBars = 36;
constexpr int kFrameMs = 33;
constexpr std::chrono::milliseconds kAnimationStep{100};   // animations : dix images par seconde
constexpr int kPackExitCode = 3;                          // code de retour propre au pack (EF-LOAD-04)
int exitCode = 1;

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

// Aiguilles des vu-mètres, pour les trois appareils : niveau efficace en dBFS (0 : pleine
// échelle), avec l'inertie des vu-mètres du tuner
class Needles {
public:
    void apply(ScreenState& state, double left, double right) {
        const Clock::time_point now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - last_).count();
        last_ = now;
        needles_[0].advance(left, elapsed);
        needles_[1].advance(right, elapsed);
        state.set("niveau_g", decibels(needles_[0].amplitude()));
        state.set("niveau_d", decibels(needles_[1].amplitude()));
    }

private:
    // Au quart de décibel, pour ne pas redessiner sans raison
    static double decibels(double amplitude) {
        return std::round(std::clamp(20 * std::log10(std::max(amplitude, 1e-6)), -40.0, 0.0) * 4) / 4;
    }
    webradio::VuNeedle needles_[2];
    Clock::time_point last_{Clock::now()};
};

#ifdef CDP_STYLE_CD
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
        extras.shuffle = shuffle_;
        extras.repeat = repeat_;
        ScreenState state = cdState(controller_->viewModel(), disc, extras);
        const std::array<double, 2> levels =
            disc.playing ? engine_.getOutputLevels() : std::array<double, 2>{-120, -120};
        needles_.apply(state, levels[0], levels[1]);
        return state;
    }
    void send(const Command& command, const ScreenState& state) override {
        const bool shuffle = command.name == "aleatoire", repeat = command.name == "repetition";
        if (shuffle || repeat) {
            // La touche agit au relâchement, comme les autres
            if ((command.phase == Phase::Release || command.phase == Phase::Tap) && state.command(command.name).available) {
                bool& mode = shuffle ? shuffle_ : repeat_;
                mode = !mode;
                engine_.setPlayModes(shuffle_, repeat_);
            }
            return;
        }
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
    bool shuffle_{false};
    bool repeat_{false};
    Needles needles_;
};
#endif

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
        // Le tuner mesure par rapport à sa référence : on revient à la pleine échelle
        const std::array<double, 2> measured = engine_->vuLevels();
        const double reference = webradio::EngineConfig{}.vuReferenceDbfs;
        needles_.apply(state, measured[0] + reference, measured[1] + reference);
        toPercent(state.spectrum, webradio::RadioEngine::Options{}.spectrumLevels);
        if (!view.logo.empty()) {
            state.cover = decoder_.decode(view.logo, "station");
        }
        for (size_t i = 0; i < state.memories.size() && i < logos_.size(); ++i) {
            Picture& picture = state.memories[i].picture;
            if (picture.encoded) {
                picture = logos_[i].decode(*picture.encoded, "station");
            }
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
    std::array<Decoder, webradio::kPresets> logos_;
    Needles needles_;
};

class UsbSource : public Source {
public:
    // `folders` : explorateur dessiné par le style, ou nul pour garder le sélecteur du système
    bool load(Switch requestSwitch, std::unique_ptr<FolderWindow> folders, std::string& error) {
        runtime_ = cdpusb::UsbRuntime::create(error);
        if (!runtime_) {
            return false;
        }
        if (folders) {
            folders_ = folders.get();
            runtime_->useFolderPicker(std::move(folders));
        }
        cdpusb::UsbHooks hooks;
        hooks.switchTo = std::move(requestSwitch);
        runtime_->start(std::move(hooks));
        return true;
    }

    Needles needles_;

    // Le contrôleur attend le fil du sélecteur : il faut d'abord le libérer
    ~UsbSource() override {
        if (folders_) {
            folders_->shutdown();
        }
    }
    FolderWindow* folders() const { return folders_; }
    std::string id() const override { return "usb"; }
    bool isOn() const override { return runtime_->controller().isOn(); }
    void activate() override { runtime_->controller().powerOn(true); }
    void deactivate() override { runtime_->controller().powerOff(); }
    void tick(Clock::time_point now) override { runtime_->controller().tick(now); }
    ScreenState state() override {
        const cdpusb::UsbView view = runtime_->controller().view();
        ScreenState state = usbState(view);
        needles_.apply(state, view.levelLeft, view.levelRight);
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
    FolderWindow* folders_{nullptr};    // possédé par runtime_
};

// Ce qui décide d'un nouveau dessin
std::string signature(const ScreenState& s) {
    std::ostringstream out;
    for (const std::string& name : s.dial) {
        out << name << ';';
    }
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
            out << item.number << item.text << item.detail << item.current << item.filled
                << static_cast<const void*>(item.picture.rgba ? item.picture.rgba->data() : nullptr);
        }
    }
    for (int level : s.spectrum) {
        out << level << ',';
    }
    out << static_cast<const void*>(s.cover.rgba ? s.cover.rgba->data() : nullptr);
    const Window& window = s.window;
    out << static_cast<int>(window.kind) << window.title << window.input << window.selected << window.loading
        << window.confirm << window.page << window.eye << window.enabled << window.choices.size();
    for (int level : window.levels) {
        out << level << ',';
    }
    for (const std::string& line : window.lines) {
        out << line;
    }
    for (const ListItem& item : window.items) {
        out << static_cast<const void*>(item.picture.rgba ? item.picture.rgba->data() : nullptr);
        out << item.text << item.detail << item.current;
    }
    return out.str();
}

class StyleInterfacePlugin : public IInterfacePlugin {
public:
    ~StyleInterfacePlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        // Sans pack, les appareils n'ont ni durées ni réglages : ils bloqueraient sans rien dessiner
        if (!cdpack::sharedResources()) {
            packFailure();
            return false;
        }
        if (!loadFirstStyle()) {
            return false;
        }
        // Données communes à tous les styles, installées à côté d'eux
        engine_ = engine;
        // Réglages de chaque appareil appliqués dès le démarrage
        for (const cdp::EqDevice device : {cdp::EqDevice::Cd, cdp::EqDevice::Tuner, cdp::EqDevice::Usb}) {
            cdp::syncEqualizerFromDisk(device);
        }
        sendCdEqualizer();
        const fs::path common = stylesRoot() / "commun";
        installMessages(common / "messages");
        const Switch requestSwitch = [this](const std::string& target) { switchTarget_ = target; };

        std::string error;
#ifdef CDP_STYLE_CD
        auto cd = std::make_unique<CdSource>(*engine);
        if (!cd->load(common / "cd.json", requestSwitch, error)) {
            report(error);
            return false;
        }
        CdSource* disc = cd.get();
        sources_.push_back(std::move(cd));
#endif
        sources_.push_back(std::make_unique<RadioSource>(
            webradio::loadRadioSetup(cdp::executableDir(), "", ""), requestSwitch));
        auto usb = std::make_unique<UsbSource>();
        usb_ = usb.get();
        if (usb->load(requestSwitch, folderWindow(), error)) {
            sources_.push_back(std::move(usb));
        } else {
            report("lecteur USB : " + error);
            usb_ = nullptr;
        }

        if (!openWindow()) {
            return false;
        }
#ifdef CDP_STYLE_CD
        disc->connect();
#endif
        const std::string stateDir = environment("CDPLAT_IN3D_STATE_DIR");
        std::vector<cdphost::IAppliance*> appliances;
        for (const auto& source : sources_) {
            appliances.push_back(source.get());
        }
        switcher_ = std::make_unique<cdphost::SourceSwitcher>(
            appliances, (stateDir.empty() ? cdp::cacheDir() : cdp::pathFromUtf8(stateDir)) / "source.json",
            environment("CDPLAT_IN3D_SOURCE"));
        // Sorties sonores à proposer (ALSA seulement) ; au premier lancement, la question est posée
        soundDevices_ = cdp::playbackDevices();
        soundChoosable_ = !cdp::listSoundCards().empty();
        if (soundChoosable_ && !cdp::loadOutputChoice(cdp::audioConfFile()) &&
            environment("CDPLAT_IN3D_SCREENSHOT").empty()) {
            openSound(true);
        }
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
            waitInputs();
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
            wifi_.tick(now);
            pollWifi(now);
            int w = 0, h = 0;
            outputSize(w, h);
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
            if (FolderWindow* folders = openFolders()) {
                if (&active() != static_cast<Source*>(usb_) || !active().isOn()) {
                    folders->cancel();
                } else {
                    state_.window = folders->window();
                }
            }
            if (rotationOpen_) {
                state_.window = rotationWindow();
            }
            if (stylesOpen_) {
                state_.window = styleWindow();
            }
            if (soundOpen_) {
                state_.window = soundWindow();
            }
            if (configOpen_) {
                state_.window = configWindow();
            }
            state_.commands["configuration"].available = true;
            // Voyant Wi-Fi : masqué sans Wi-Fi, un arc de plus par niveau de signal
            state_.set("wifi", wifiLevel_ >= 0);
            for (int bar = 1; bar <= 3; ++bar) {
                state_.set("wifi" + std::to_string(bar), wifiLevel_ >= bar);
            }
            if (wifi_.isOpen()) {
                state_.window = wifi_.window();
            }
            if (cdp::takeVolumeWarning()) {
                warningUntil_ = now + std::chrono::seconds(6);
            }
            if (now < warningUntil_) {
                state_.window = Window{};
                state_.window.kind = WindowKind::Message;
                state_.window.title = cdpack::text("volume.limite.titre");
                state_.window.lines = {cdpack::text("volume.limite.texte",
                                                    {{"valeur", std::to_string(cdp::volumeLimit())}})};
            }
            // Raspberry éteint depuis 5 secondes sans remise en marche : arrêt du système
            if (raspberry_ && powerTimer_.update(active().id(), active().isOn(), now)) {
                powerOffAt_ = now + std::chrono::seconds(1);    // le temps d'afficher le message
                dirty_ = true;
            }
            if (powerOffAt_ != Clock::time_point{}) {
                state_.window = Window{};
                state_.window.kind = WindowKind::Message;
                state_.window.title = cdpack::text("systeme.extinction.titre");
                state_.window.lines = {cdpack::text("systeme.extinction.texte")};
            }
            if (!spectrum_) {
                state_.spectrum.clear();    // il ne doit pas non plus provoquer de redessin
            }
            std::string next = signature(state_);
            if (carousel()) {
                drawn.clear();
            } else if (redraw_ || dirty_ || now < redrawUntil_ || next != drawn ||
                       (view_->animating() && now - animated_ >= kAnimationStep)) {
                animated_ = now;
                view_->setTime(std::chrono::duration<double>(now - started).count());
                const auto before = Clock::now();
                if (redraw_ || now < redrawUntil_) {
                    view_->invalidate();
                }
                present(view_->update(canvas_, state_));
                drawTime += std::chrono::duration<double, std::milli>(Clock::now() - before).count();
                ++frames;
                drawn = std::move(next);
                redraw_ = false;
                dirty_ = false;
            }
            // Après le dessin du message ; « poweroff » laisse init arrêter l'application
            if (powerOffAt_ != Clock::time_point{} && now >= powerOffAt_) {
                powerOffAt_ = {};
                if (!cdp::powerOffSystem()) {
                    report("extinction refusée par le système");
                }
            }
#ifdef CDP_STYLE_FRAMEBUFFER
            // Chaque seconde : rallume l'écran et recouvre ce qu'un autre programme y aurait écrit
            if (screen_ && !carouselOpen() && now - refreshed_ >= std::chrono::seconds(1)) {
                refreshed_ = now;
                screen_->unblank();
                screen_->present(canvas_, {canvas_.bounds()});
            }
#endif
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
        usb_ = nullptr;
#ifdef CDP_STYLE_FRAMEBUFFER
        screen_.reset();        // rend la console
#endif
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

#ifdef CDP_STYLE_FRAMEBUFFER
    // Sans serveur graphique (Raspberry Pi), la façade s'écrit directement sur l'écran
    static bool directOutput() {
        const std::string output = environment("CDPLAT_IN3D_OUTPUT");
        return output == "framebuffer" ||
               (output.empty() && environment("DISPLAY").empty() && environment("WAYLAND_DISPLAY").empty());
    }

    static fs::path rotationFile() { return cdp::dataDir() / "rotation"; }

    // L'appareil s'éteint en coupant le courant : le choix est écrit sur la carte avant de
    // remplacer l'ancien, pour ne jamais laisser un fichier vide
    static bool saveRotation(int degrees) {
        const fs::path file = rotationFile();
        const fs::path partial = fs::path(file) += ".tmp";
        const std::string text = std::to_string(degrees) + "\n";
        const int out = ::open(partial.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (out < 0) {
            return false;
        }
        bool ok = ::write(out, text.data(), text.size()) == static_cast<ssize_t>(text.size());
        ok = ::fsync(out) == 0 && ok;
        ok = ::close(out) == 0 && ok;
        if (!ok || ::rename(partial.c_str(), file.c_str()) != 0) {
            return false;
        }
        const int folder = ::open(file.parent_path().c_str(), O_RDONLY);
        if (folder >= 0) {
            ok = ::fsync(folder) == 0;
            ::close(folder);
        }
        return ok;
    }

    bool openScreen() {
        // Disposition du clavier : AZERTY en français, sauf avis contraire
        std::string keyboard = environment("CDPLAT_IN3D_KEYBOARD");
        if (keyboard.empty()) {
            keyboard = environment("CDPLAT_IN3D_LANG") == "en" ? "qwerty" : "azerty";
        }
        screen_ = std::make_unique<Framebuffer>();
        std::string error;
        if (!screen_->open(environment("CDPLAT_IN3D_FB"), keyboard == "azerty", error)) {
            report(error);
            screen_.reset();
            return false;
        }
        if (environment("CDPLAT_IN3D_ORIENTATION") == "portrait") {
            screen_->portrait();
        }
        // L'angle demandé au lancement, sinon celui choisi à l'écran
        std::string rotation = environment("CDPLAT_IN3D_ROTATION");
        if (rotation.empty()) {
            std::ifstream(rotationFile()) >> rotation;
        }
        if (rotation == "90" || rotation == "180" || rotation == "270") {
            screen_->rotate(std::stoi(rotation));
        }
        return true;
    }
#endif

    // Pack absent ou invalide (EF-LOAD-04) : les erreurs au journal et à l'écran, puis arrêt.
    // Seuls textes d'interface écrits dans le code, le pack étant justement indisponible
    void packFailure() {
        exitCode = kPackExitCode;
        std::vector<std::string> lines = cdpack::sharedErrors();
        for (const std::string& line : lines) {
            report(line);
        }
        const char* title = "Interface indisponible / Interface unavailable";
        report(title);
        const std::string capture = environment("CDPLAT_IN3D_SCREENSHOT");
#ifdef CDP_STYLE_FRAMEBUFFER
        if (directOutput()) {
            // Sans serveur graphique, pas de boîte de dialogue : la liste est dessinée sur l'écran
            if (!loadFirstStyle() || !openWindow()) {
                return;
            }
            int w = 0, h = 0;
            outputSize(w, h);
            canvas_.resize(w, h);
            view_->resize(w, h);
            ScreenState state;
            state.window.kind = WindowKind::Message;
            state.window.title = title;
            state.window.lines = std::move(lines);
            present(view_->update(canvas_, state));
            if (!capture.empty()) {
                stbi_write_png(capture.c_str(), canvas_.width(), canvas_.height(), 4,
                               canvas_.image().rgba.data(), canvas_.width() * 4);
                return;
            }
            // Laisse le temps de lire avant que le lanceur ne relance l'application
            std::this_thread::sleep_for(std::chrono::seconds(60));
            return;
        }
#endif
        if (!capture.empty()) {
            return;     // capture automatisée : personne pour fermer la boîte
        }
        std::string text;
        for (const std::string& line : lines) {
            text += line + '\n';
        }
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text.c_str(), nullptr);
    }

    bool openWindow() {
        makeView();
#ifdef CDP_STYLE_FRAMEBUFFER
        if (directOutput()) {
            return openScreen();
        }
#endif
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
        const SDL_WindowFlags flags =
#ifdef __ANDROID__
            SDL_WINDOW_OPENGL |     // le carrousel 3D dessine dans cette même fenêtre
#endif
            SDL_WINDOW_RESIZABLE | (environment("CDPLAT_IN3D_FULLSCREEN") == "1" ? SDL_WINDOW_FULLSCREEN : 0);
        window_ = SDL_CreateWindow("CDPlat-in3D", w, h, flags);
        if (!window_) {
            report(std::string("fenêtre : ") + SDL_GetError());
            return false;
        }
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
            // Avertissement affiché : sa touche le ferme, sans toucher à ce qui est derrière
            if (Clock::now() < warningUntil_ && command.name.rfind("fenetre.", 0) == 0) {
                if (command.phase == Phase::Tap && command.name != "fenetre.defiler") {
                    warningUntil_ = {};
                    dirty_ = true;
                }
                continue;
            }
            if (command.name == "configuration") {
                if (command.phase == Phase::Release || command.phase == Phase::Tap) {
                    openConfig();
                }
                continue;
            }
            if (configOpen_) {
                configCommand(command);
            } else if (wifi_.isOpen()) {
                wifi_.handle(command, Clock::now());
                dirty_ = true;
            } else if (soundOpen_) {
                soundCommand(command);
            } else if (stylesOpen_) {
                styleCommand(command);
            } else if (rotationOpen_) {
                rotationCommand(command);
            } else if (FolderWindow* folders = openFolders()) {
                folders->handle(command);
                dirty_ = true;
            } else if (equalizerShown()) {
                eq_.handle(command, Clock::now());
                sendCdEqualizer();
                dirty_ = true;
            } else {
                active().send(command, state_);
            }
        }
    }

    // Fenêtre de la roue crantée : les réglages disponibles sur cet appareil, à cet instant
    void openConfig() {
        config_.clear();
        config_.push_back("configuration.style");
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            config_.push_back("configuration.rotation");
        }
#endif
        if (soundChoosable_) {
            config_.push_back("configuration.son");
        }
        if (cdp::wifi::available()) {
            config_.push_back("configuration.wifi");
        }
        const std::string id = active().id();
        if (active().isOn() && state_.command("bluetooth").available) {
            config_.push_back("configuration.bluetooth");
        }
        if (id == "cd" && active().isOn() && (engine_->capabilities() & IPlayerEngine::CAP_BLUETOOTH) != 0) {
            config_.push_back("configuration.appairer");
        }
        if (id == "cd" && active().isOn() && engine_->irSensorPresent()) {
            config_.push_back("configuration.infrarouge");
        }
        if (id == "usb" && active().isOn()) {
            config_.push_back("configuration.source");
            config_.push_back("configuration.dossiers");
        }
        eq_.close();
        wifi_.close();
        rotationOpen_ = stylesOpen_ = soundOpen_ = false;
        configChoice_ = 0;
        configOpen_ = true;
        dirty_ = true;
    }

    // Interroger wpa_supplicant lance un programme : en tâche de fond, pour ne pas figer l'écran
    void pollWifi(Clock::time_point now) {
        if (wifiProbe_.valid()) {
            if (wifiProbe_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                wifiLevel_ = wifiProbe_.get();
            }
        } else if (now >= wifiNext_) {
            wifiNext_ = now + std::chrono::seconds(3);
            wifiProbe_ = std::async(std::launch::async, cdp::wifi::linkLevel);
        }
    }

    Window configWindow() const {
        Window window;
        window.kind = WindowKind::List;
        window.title = cdpack::text("configuration.titre");
        window.selected = configChoice_;
        for (const std::string& name : config_) {
            window.items.push_back({"", cdpack::text(name), "", false, true});
        }
        return window;
    }

    void configCommand(const Command& command) {
        if (command.phase != Phase::Tap) {
            return;
        }
        const int last = static_cast<int>(config_.size()) - 1;
        if (command.name == "fenetre.choisir" || command.name == "fenetre.valider") {
            const int choice = command.name == "fenetre.choisir" ? command.value : configChoice_;
            if (choice >= 0 && choice <= last) {
                openSetting(config_[static_cast<size_t>(choice)]);
            }
        } else if (command.name == "fenetre.defiler") {
            configChoice_ = std::clamp(configChoice_ + command.value, 0, std::max(0, last));
        } else if (command.name == "fenetre.fermer") {
            configOpen_ = false;
        }
        dirty_ = true;
    }

    void openSetting(const std::string name) {
        configOpen_ = false;
        if (name == "configuration.style") {
            openStyles();
        } else if (name == "configuration.son") {
            openSound(false);
        } else if (name == "configuration.wifi") {
            wifi_.open(Clock::now());
        } else if (name == "configuration.rotation") {
            rotationOpen_ = true;
            rotationChoice_ = currentRotation() / 90;
        } else {
            // Affaire de l'appareil affiché ; tuner et USB ouvrent leur liste comme par leur touche
            const bool key = name == "configuration.bluetooth" && std::string(active().id()) != "cd";
            active().send({key ? "bluetooth" : name, Phase::Tap, 0, {}}, state_);
        }
    }

    void openSound(bool first) {
        eq_.close();
        rotationOpen_ = stylesOpen_ = false;
        soundFirst_ = first;
        soundCards_ = cdp::listSoundCards();
        const cdp::OutputKind saved =
            cdp::loadOutputChoice(cdp::audioConfFile()).value_or(cdp::OutputKind::Auto);
        soundChoice_ = static_cast<int>(saved);     // l'ordre de kOutputKinds suit l'énumération
        soundOpen_ = true;
        dirty_ = true;
    }

    Window soundWindow() const {
        Window window;
        window.kind = WindowKind::List;
        window.title = cdpack::text(soundFirst_ ? "son.titre.premier" : "son.titre.choix");
        window.selected = soundChoice_;
        const cdp::OutputKind saved =
            cdp::loadOutputChoice(cdp::audioConfFile()).value_or(cdp::OutputKind::Auto);
        for (const cdp::OutputKind kind : cdp::kOutputKinds) {
            std::string name = cdpack::text(std::string("son.sortie.") + cdp::outputId(kind));
            if (kind != cdp::OutputKind::Auto && cdp::outputDevices(kind, soundCards_).empty()) {
                name = cdpack::text("son.sortie.absente", {{"sortie", name}});
            }
            window.items.push_back({"", name, "", kind == saved, true});
        }
        return window;
    }

    void soundCommand(const Command& command) {
        if (command.phase != Phase::Tap) {
            return;
        }
        const int last = static_cast<int>(std::size(cdp::kOutputKinds)) - 1;
        if (command.name == "fenetre.choisir" || command.name == "fenetre.valider") {
            const int choice = command.name == "fenetre.choisir" ? command.value : soundChoice_;
            if (choice >= 0 && choice <= last) {
                chooseSound(cdp::kOutputKinds[choice]);
            }
        } else if (command.name == "fenetre.defiler") {
            soundChoice_ = std::clamp(soundChoice_ + command.value, 0, last);
        } else if (command.name == "fenetre.fermer") {
            // Question du premier lancement écartée : « automatique », pour ne plus la poser
            if (soundFirst_) {
                chooseSound(cdp::OutputKind::Auto);
            }
            soundOpen_ = false;
        }
        dirty_ = true;
    }

    // Le son est ouvert au démarrage : une autre sortie demande de relancer le programme
    void chooseSound(cdp::OutputKind kind) {
        soundOpen_ = false;
        if (!cdp::saveOutputChoice(cdp::audioConfFile(), kind)) {
            report("sortie sonore : choix non enregistré");
            return;
        }
        // DAC GPIO pas encore vu : sur le Raspberry, le lanceur charge son pilote à la relance
        const bool load = kind == cdp::OutputKind::Gpio && !environment("CDPLAT_IN3D_RESPAWN").empty() &&
                          cdp::outputDevices(kind, soundCards_).empty();
        if (load || cdp::playbackDevices(kind) != soundDevices_) {
            exitCode = kPluginRestartCode;
            running_ = false;
        }
    }

    // Dossiers de styles installés à côté du programme
    static fs::path stylesRoot() {
        // Android : les styles sont copiés des assets dans le stockage de l'application
        const std::string given = environment("CDPLAT_IN3D_STYLES_DIR");
        if (!given.empty()) {
            return cdp::pathFromUtf8(given);
        }
        // À côté de l'exécutable (Windows, build) ; sinon dans share/ (paquet Linux)
        const fs::path beside = cdp::executableDir() / "styles";
        std::error_code ec;
        return fs::is_directory(beside, ec) ? beside
                                            : cdp::executableDir().parent_path() / "share" / "cdplat-in3d" / "styles";
    }

    static fs::path styleFile() {
        const std::string stateDir = environment("CDPLAT_IN3D_STATE_DIR");
        return (stateDir.empty() ? cdp::cacheDir() : cdp::pathFromUtf8(stateDir)) / "style.txt";
    }

    // Dossier forcé, puis style choisi à la dernière utilisation, puis Champagne
    bool loadFirstStyle() {
        std::vector<fs::path> candidates;
        const std::string forced = environment("CDPLAT_IN3D_STYLE_DIR");
        if (!forced.empty()) {
            candidates.push_back(cdp::pathFromUtf8(forced));
        } else {
            std::ifstream saved(styleFile());
            std::string id;
            if (saved >> id && id.find_first_of("/\\.") == std::string::npos) {
                candidates.push_back(stylesRoot() / id);
            }
            candidates.push_back(stylesRoot() / "champagne");
        }
        for (const fs::path& directory : candidates) {
            if (loadFrom(directory)) {
                return true;
            }
        }
        return false;
    }

    bool loadFrom(const fs::path& directory) {
        Style fresh;
        std::vector<std::string> errors;
        if (!loadStyle(cdp::pathToUtf8(directory), fresh, errors)) {
            for (const std::string& error : errors) {
                report(error);
            }
            return false;
        }
        style_ = std::move(fresh);
        styleDirectory_ = directory;
        return true;
    }

    void makeView() {
        view_ = std::make_unique<View>(style_, environment("CDPLAT_IN3D_LANG") == "en" ? "en" : "fr");
#ifndef CDP_STYLE_CD
        view_->setDisc(false);
#endif
        view_->setSpectrum(spectrum_);
    }

    void openStyles() {
        styles_.clear();
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(stylesRoot(), ec)) {
            std::ifstream manifest(entry.path() / "style.json");
            const auto json = nlohmann::json::parse(manifest, nullptr, false);
            if (json.is_object()) {
                styles_.push_back({entry.path(), json.value("nom", cdp::pathToUtf8(entry.path().filename()))});
            }
        }
        std::sort(styles_.begin(), styles_.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
        styleChoice_ = 0;
        for (size_t i = 0; i < styles_.size(); ++i) {
            if (styles_[i].first.filename() == styleDirectory_.filename()) {
                styleChoice_ = static_cast<int>(i);
            }
        }
        rotationOpen_ = false;
        stylesOpen_ = !styles_.empty();
        dirty_ = true;
    }

    Window styleWindow() const {
        Window window;
        window.kind = WindowKind::List;
        window.title = "Style";
        window.selected = styleChoice_;
        for (const auto& [directory, name] : styles_) {
            const bool current = directory.filename() == styleDirectory_.filename();
            window.items.push_back({"", name, "", current, true});
        }
        return window;
    }

    void styleCommand(const Command& command) {
        if (command.phase != Phase::Tap) {
            return;
        }
        const int last = static_cast<int>(styles_.size()) - 1;
        if (command.name == "fenetre.choisir" || command.name == "fenetre.valider") {
            const int choice = command.name == "fenetre.choisir" ? command.value : styleChoice_;
            if (choice >= 0 && choice <= last) {
                changeStyle(styles_[static_cast<size_t>(choice)].first);
            }
        } else if (command.name == "fenetre.defiler") {
            styleChoice_ = std::clamp(styleChoice_ + command.value, 0, std::max(0, last));
        } else if (command.name == "fenetre.fermer") {
            stylesOpen_ = false;
        }
        dirty_ = true;
    }

    // Changement immédiat : la lecture continue, seul le dessin est remplacé
    void changeStyle(const fs::path& directory) {
        stylesOpen_ = false;
        if (!loadFrom(directory)) {
            return;
        }
        std::ofstream(styleFile()) << cdp::pathToUtf8(directory.filename()) << '\n';
        makeView();
        view_->resize(canvas_.width(), canvas_.height());
        redraw_ = true;
    }

    Window rotationWindow() const {
        const ScreenState none;
        Window window;
        window.kind = WindowKind::List;
        window.title = view_->format("@rotation", none);
        window.selected = rotationChoice_;
        for (const char* key : {"@rotation_0", "@rotation_90", "@rotation_180", "@rotation_270"}) {
            const bool current = static_cast<int>(window.items.size()) == currentRotation() / 90;
            window.items.push_back({"", view_->format(key, none), "", current, true});
        }
        return window;
    }

    int currentRotation() const {
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            return screen_->rotation();
        }
#endif
        return 0;
    }

    void rotationCommand(const Command& command) {
        if (command.phase != Phase::Tap) {
            return;
        }
        if (command.name == "fenetre.choisir" || command.name == "fenetre.valider") {
            const int choice = command.name == "fenetre.choisir" ? command.value : rotationChoice_;
            if (choice >= 0 && choice < 4) {
                rotate(choice * 90);
            }
        } else if (command.name == "fenetre.defiler") {
            rotationChoice_ = std::clamp(rotationChoice_ + command.value, 0, 3);
        } else if (command.name == "fenetre.fermer") {
            rotationOpen_ = false;
        }
        dirty_ = true;
    }

    void rotate(int degrees) {
        rotationOpen_ = false;
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            screen_->rotate(degrees);
            if (!saveRotation(degrees)) {
                report("rotation : choix non enregistré");
            }
            redraw_ = true;
        }
#else
        (void)degrees;
#endif
    }

    FolderWindow* openFolders() const {
        FolderWindow* folders = usb_ ? usb_->folders() : nullptr;
        return folders && folders->isOpen() ? folders : nullptr;
    }

    // Sans bureau (ou sans programme de sélection), le style dessine lui-même les dossiers
    std::unique_ptr<FolderWindow> folderWindow() const {
#ifdef CDP_STYLE_FRAMEBUFFER
        if (directOutput() || !cdpusb::makeFolderPicker()->available()) {
            const View view(style_, environment("CDPLAT_IN3D_LANG") == "en" ? "en" : "fr");
            const ScreenState none;
            std::vector<fs::path> places;
            const std::string home = environment("HOME");
            if (!home.empty()) {
                places.push_back(cdp::pathFromUtf8(home));
            }
            for (const char* place : {"/media", "/run/media", "/mnt"}) {
                places.emplace_back(place);
            }
            return std::make_unique<FolderWindow>(
                FolderWindow::Labels{view.format("@dossier_lieux", none), view.format("@dossier_choisir", none),
                                     view.format("@dossier_parent", none)},
                places);
        }
#endif
        return nullptr;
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

    void outputSize(int& w, int& h) const {
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            w = screen_->width();
            h = screen_->height();
            return;
        }
#endif
        SDL_GetWindowSizeInPixels(window_, &w, &h);
    }

    bool carouselOpen() const {
#ifdef CDP_STYLE_CARROUSEL_3D
        return flow_.isOpen();
#else
        return false;
#endif
    }

    // La fenêtre des albums en 3D, sur la sortie directe ; vrai si elle a pris l'écran. En cas
    // d'échec, le carrousel à plat du style la remplace jusqu'à la fin
    bool carousel() {
#ifdef CDP_STYLE_CARROUSEL_3D
        const bool wanted = !flowFailed_ && state_.window.kind == WindowKind::Covers &&
                            environment("CDPLAT_IN3D_CARROUSEL") != "plat";
        if (wanted && !flow_.isOpen()) {
            std::string error;
            if (!flow_.open(style_, currentRotation(), error, window_)) {
                report(error);
                flowFailed_ = true;
                redraw_ = true;
                return false;
            }
        }
        if (!wanted) {
            closeCarousel();
            return false;
        }
        if (!window_ && !flow_.pumpEvents()) {
            running_ = false;
        }
        carouselMoving_ = flow_.draw(state_.window, view_->format("@fenetre_fermer", state_));
        return true;
#else
        return false;
#endif
    }

    void closeCarousel() {
#ifdef CDP_STYLE_CARROUSEL_3D
        if (flow_.isOpen()) {
            flow_.close();
            carouselMoving_ = false;
            redraw_ = true;         // l'écran a été repris : tout est à redonner
        }
#endif
    }

    // Contacts du carrousel 3D ; faux s'il n'est pas affiché
    bool carouselPointer(Phase phase, float x, float y) {
#ifdef CDP_STYLE_CARROUSEL_3D
        if (!flow_.isOpen() || state_.window.kind != WindowKind::Covers) {
            return false;
        }
        if (phase == Phase::Press) {
            flowTouch_.press(x, y);
        } else if (phase == Phase::Tap) {
            send(flowTouch_.move(flow_.layout(), x, y));
        } else {
            send(flowTouch_.release(flow_.layout(), state_.window, x, y));
        }
        return true;
#else
        (void)phase; (void)x; (void)y;
        return false;
#endif
    }

    void waitInputs() {
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            std::vector<Input> inputs;
            screen_->poll(inputs, carouselMoving_ ? 0 : kFrameMs);
            for (const Input& in : inputs) {
                switch (in.type) {
                    case Input::Type::Down:  press(in.x, in.y); break;
                    case Input::Type::Up:    release(in.x, in.y); break;
                    case Input::Type::Move:  drag(in.x, in.y); break;
                    case Input::Type::Wheel: wheel(in.step); break;
                    case Input::Type::Key:   keyDown(in.key, in.ctrl, in.shift, in.repeat); break;
                }
            }
            return;
        }
#endif
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, carouselMoving_ ? 0 : kFrameMs)) {
            do {
                handle(event);
            } while (SDL_PollEvent(&event));
        }
    }

    void drag(float x, float y) {
        if (!carouselPointer(Phase::Tap, x, y)) {
            send(view_->move(x, y));
        }
    }

    void press(float x, float y) {
        if (carouselPointer(Phase::Press, x, y)) {
            return;
        }
        send(view_->press(x, y));
        dirty_ = true;
    }

    void release(float x, float y) {
        if (carouselPointer(Phase::Release, x, y)) {
            return;
        }
        send(view_->release(x, y));
        dirty_ = true;
    }

    // Fenêtre ouverte : la molette parcourt sa liste
    void wheel(int step) {
        const bool open = state_.window.kind != WindowKind::None;
        send({Command{open ? "fenetre.defiler" : "volume.pas", Phase::Tap, open ? -step : step, {}}});
    }

    void keyDown(const std::string& name, bool ctrl, bool shift, bool repeat) {
        if (name.empty()) {
            return;
        }
        if (wifi_.isOpen() && !ctrl) {
            wifi_.key(name, shift, Clock::now());
            dirty_ = true;
        } else if ((configOpen_ || soundOpen_ || rotationOpen_ || stylesOpen_) && !ctrl) {
            const char* command = name == "ArrowUp" || name == "ArrowDown" ? "fenetre.defiler"
                                  : name == "Enter"                        ? "fenetre.valider"
                                  : name == "Escape"                       ? "fenetre.fermer"
                                                                           : nullptr;
            if (command) {
                const Command choice{command, Phase::Tap, name == "ArrowUp" ? -1 : 1, {}};
                if (configOpen_) {
                    configCommand(choice);
                } else if (soundOpen_) {
                    soundCommand(choice);
                } else if (stylesOpen_) {
                    styleCommand(choice);
                } else {
                    rotationCommand(choice);
                }
            }
        } else if (FolderWindow* folders = openFolders(); folders && !ctrl) {
            folders->key(name);
            dirty_ = true;
        } else if (equalizerShown() && !ctrl) {
            eq_.key(name, Clock::now());     // le clavier reste à la fenêtre
            sendCdEqualizer();
            dirty_ = true;
        } else if (!repeat) {
            active().key(name, ctrl, shift);
        }
    }

    void handle(const SDL_Event& event) {
        const float density = SDL_GetWindowPixelDensity(window_);
        switch (event.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running_ = false;
                break;
            case SDL_EVENT_WINDOW_MOVED:
            case SDL_EVENT_WINDOW_RESIZED:
                if (window_ && event.window.windowID == SDL_GetWindowID(window_)) {
                    closeCarousel();
                }
                break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_DID_ENTER_FOREGROUND:
                redraw_ = true;
                redrawUntil_ = Clock::now() + std::chrono::milliseconds(600);
                break;
            case SDL_EVENT_WINDOW_EXPOSED:
                redraw_ = true;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    press(event.button.x * density, event.button.y * density);
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (event.button.button == SDL_BUTTON_LEFT) {
                    release(event.button.x * density, event.button.y * density);
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (event.motion.state & SDL_BUTTON_LMASK) {
                    drag(event.motion.x * density, event.motion.y * density);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (event.wheel.y != 0) {
                    wheel(event.wheel.y > 0 ? 1 : -1);
                }
                break;
            case SDL_EVENT_KEY_DOWN:
                // Bouton Retour d'Android : ferme la fenêtre ouverte, sinon quitte
                if (event.key.key == SDLK_AC_BACK) {
                    if (state_.window.kind != WindowKind::None) {
                        send({Command{"fenetre.fermer", Phase::Tap, 0, {}}});
                    } else {
                        running_ = false;
                    }
                    break;
                }
                keyDown(cdpui::keyName(event.key.key), (event.key.mod & SDL_KMOD_CTRL) != 0,
                        (event.key.mod & SDL_KMOD_SHIFT) != 0, event.key.repeat);
                break;
            default:
                break;
        }
    }

    // N'envoie à l'écran que les zones redessinées
    void present(const std::vector<IRect>& areas) {
#ifdef CDP_STYLE_FRAMEBUFFER
        if (screen_) {
            screen_->present(canvas_, areas);
            return;
        }
#endif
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
    Clock::time_point animated_{};
#ifdef CDP_STYLE_CARROUSEL_3D
    CarouselGles flow_;
    CarouselTouch flowTouch_;
    bool flowFailed_{false};
#endif
#ifdef CDP_STYLE_FRAMEBUFFER
    std::unique_ptr<Framebuffer> screen_;
    Clock::time_point refreshed_{};
#endif
    bool carouselMoving_{false};
    std::vector<std::unique_ptr<Source>> sources_;
    Clock::time_point redrawUntil_{};   // surface recréée : on redessine un instant
    UsbSource* usb_{nullptr};
    std::vector<std::string> soundDevices_;     // sortie en service depuis le démarrage
    std::vector<cdp::SoundCard> soundCards_;    // cartes présentes à l'ouverture de la fenêtre
    int soundChoice_{0};
    bool soundChoosable_{false};
    bool soundOpen_{false};
    bool soundFirst_{false};
    std::vector<std::string> config_;           // réglages proposés par la roue crantée
    std::future<int> wifiProbe_;
    Clock::time_point wifiNext_{};
    int wifiLevel_{-1};
    Clock::time_point warningUntil_{};    // plafond du volume HDMI dépassé
    int configChoice_{0};
    bool configOpen_{false};
    WifiWindow wifi_;
    std::unique_ptr<cdphost::SourceSwitcher> switcher_;
    ScreenState state_;
    std::string switchTarget_;
    bool rotationOpen_{false};
    // Cartes trop faibles : pochette en fond à la place de l'analyseur de spectre
    const bool spectrum_{environment("CDPLAT_IN3D_SPECTRUM") != "0" && !cdp::onArmv6()};
    const bool raspberry_{cdp::onRaspberryPi()};
    cdp::PowerOffTimer powerTimer_;
    Clock::time_point powerOffAt_{};    // extinction demandée, message à l'écran
    bool stylesOpen_{false};
    int styleChoice_{0};
    std::vector<std::pair<fs::path, std::string>> styles_;
    fs::path styleDirectory_;
    int rotationChoice_{0};
    bool redraw_{true};     // tout redessiner
    bool dirty_{false};     // comparer, même si l'état n'a pas changé
    std::atomic<bool> running_{false};
};

} // namespace

DECLARE_PLUGIN(StyleInterfacePlugin)
CDP_PLUGIN_EXPORT int pluginExitCode() { return exitCode; }
