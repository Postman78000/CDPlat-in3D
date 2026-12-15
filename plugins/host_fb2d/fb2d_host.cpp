// Hôte de l'interface 2D en framebuffer (issue #34) : plugin chargé par cdplayer (--plugin), sans
// OpenGL ni 3D. Il affiche l'appareil à partir des images exportées par export_2d.
//
// Réglages (environnement ; cdplayer les remplit depuis ses options) :
//   CDPLAT_IN3D_FB2D_ASSETS  dossier de l'export (export_2d) ; un dossier de définition est aussi accepté
//   CDPLAT_IN3D_RESOLUTION   « LxH » ou nom de définition (fhd) : remplace le mode lu sur l'écran
//   CDPLAT_IN3D_ORIENTATION  paysage ou portrait : remplace l'orientation déduite de l'écran
//   CDPLAT_IN3D_FINISH       finition des images (champagne par défaut)
//   CDPLAT_IN3D_SOURCE       appareil affiché au départ : cd (défaut) radio (tuner) ou usb ; ignoré en mode pile
//   Mode pile : sur un écran 16/9 ou 16/10 en paysage de 1280 de large au moins (ou avec CDPLAT_IN3D_RESOLUTION
//   de cette forme), les trois appareils sont superposés, à partir des images « pile » de l'export ;
//   sinon un appareil à la fois
//   CDPLAT_IN3D_RADIO_FACADE façade du tuner, 1 à 3 (celle de webradio.conf par défaut)
//   CDPLAT_IN3D_FB2D         « fb » (framebuffer, défaut sous Linux) ou « window » (fenêtre SDL)
//   CDPLAT_IN3D_FB           périphérique du framebuffer (/dev/fb0 par défaut)
#include "cd_appliance2d.h"
#include "definition_choice.h"
#include "pile_appliance2d.h"
#include "platform.h"
#ifdef CDP_FB2D_RADIO
#include "radio_appliance2d.h"
#include "core/platform_paths.h"
#endif
#ifdef CDP_FB2D_USB
#include "usb_appliance2d.h"
#endif

#include "core/plugin_interface.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "src/runtime_log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

constexpr const char* kVersion = "0.1.0";

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

class Fb2dPlugin : public IInterfacePlugin {
public:
    ~Fb2dPlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        if (!cdpack::sharedResources()) {
            for (const std::string& line : cdpack::sharedErrors()) {
                std::fprintf(stderr, "pack d'interface : %s\n", line.c_str());
            }
            return false;
        }
        const std::string assets = environment("CDPLAT_IN3D_FB2D_ASSETS");
        if (assets.empty()) {
            return fail("CDPLAT_IN3D_FB2D_ASSETS : dossier des images exportées (export_2d) à indiquer");
        }
        const std::string mode = environment("CDPLAT_IN3D_FB2D");
#ifdef __linux__
        const bool window = mode == "window";
#else
        const bool window = true;
#endif
        std::string error;
        fb2d::Request request;
        request.orientation = environment("CDPLAT_IN3D_ORIENTATION");
        request.resolution = environment("CDPLAT_IN3D_RESOLUTION");
        if (!window) {
            // Le mode réel de l'écran décide de la définition : on l'ouvre d'abord
            platform_ = fb2d::makeFramebufferPlatform(environment("CDPLAT_IN3D_FB"));
            if (!platform_ || !platform_->open(error)) {
                return fail(error.empty() ? "sortie d'affichage indisponible" : error);
            }
            request.screenWidth = platform_->width();
            request.screenHeight = platform_->height();
        }
        // Appareil affiché : le lecteur de CD, ou le tuner (dossier « tuner_f<façade> » de l'export)
        std::string device = "cd";
        const bool usbSource = environment("CDPLAT_IN3D_SOURCE") == "usb";
        if (usbSource) {
            device = "usb";
        }
        std::string finish = environment("CDPLAT_IN3D_FINISH");
        if (finish.empty()) {
            finish = "champagne";
        }
#ifdef CDP_FB2D_RADIO
        webradio::RadioSetup radioSetup;
        const bool radio = environment("CDPLAT_IN3D_SOURCE") == "radio";
        if (radio) {
            radioSetup = webradio::loadRadioSetup(cdp::executableDir(), environment("CDPLAT_IN3D_RADIO_FACADE"),
                                                  environment("CDPLAT_IN3D_RADIO_FINISH"));
            device = "tuner_f" + std::to_string(radioSetup.choices.facade);
        }
#else
        if (environment("CDPLAT_IN3D_SOURCE") == "radio") {
            return fail("tuner non construit dans cette version");
        }
#endif
        std::filesystem::path folder = assets;
        std::unique_ptr<fb2d::Appliance2d> pile;
        if (!std::filesystem::exists(folder / "description.json") && fb2d::wantsPile(request)) {
            pile = buildPile(folder, finish, request, engine, error);
        }
        if (!pile && !std::filesystem::exists(folder / "description.json")) {
            // Dossier racine de l'export : choix de la définition
            std::vector<fb2d::Variant> variants = fb2d::findVariants(folder, device, finish);
            if (variants.empty()) {
                const std::vector<std::string> finishes = fb2d::findFinishes(folder, device);
                if (!finishes.empty()) {
                    finish = finishes.front();
                    variants = fb2d::findVariants(folder, device, finish);
                }
            }
            std::string why;
            const fb2d::Variant* chosen = fb2d::chooseVariant(variants, request, why);
            if (!chosen) {
                return fail("aucune image exportée pour « " + device + " » dans " + assets + " (" + why + ")");
            }
            runtime_log::infof("[FB2D] écran %dx%d, finition %s, %s", request.screenWidth, request.screenHeight,
                               finish.c_str(), why.c_str());
            folder = chosen->folder;
        }
        std::unique_ptr<fb2d::Appliance2d> app;
        bool loaded = false;
        const bool piled = pile != nullptr;
        if (piled) {
            app = std::move(pile);
            loaded = true;
        }
#ifdef CDP_FB2D_USB
        if (!piled && usbSource) {
            auto usb = std::make_unique<fb2d::UsbAppliance2d>([this] { wake(); });
            loaded = usb->load(folder, error);
            app = std::move(usb);
        }
#else
        if (usbSource) {
            return fail("lecteur USB non construit dans cette version");
        }
#endif
#ifdef CDP_FB2D_RADIO
        if (!piled && radio) {
            auto tuner = std::make_unique<fb2d::RadioAppliance2d>(radioSetup, [this] { wake(); });
            loaded = tuner->load(folder, error);
            app = std::move(tuner);
        }
#endif
        if (!app && !piled) {
            auto player = std::make_unique<fb2d::CdAppliance2d>(*engine, [this] { wake(); });
            loaded = player->load(folder, error);
            app = std::move(player);
        }
        if (!loaded) {
            return fail(error);
        }
        app_ = std::move(app);
        if (window) {
            platform_ = fb2d::makeWindowPlatform(app_->width(), app_->height(), "CDPlat-in3D 2D");
            if (!platform_ || !platform_->open(error)) {
                return fail(error.empty() ? "sortie d'affichage indisponible" : error);
            }
        }
        canvas_.resize(app_->width(), app_->height());
        app_->connect([](const std::string& target) {
            // Bascule vers un autre appareil : pas encore disponible en 2D
            runtime_log::infof("[FB2D] bascule vers « %s » : pas encore disponible", target.c_str());
        });
        app_->activate();
        running_ = true;
        return true;
    }

    // Thread de mise à jour de l'hôte : il ne fait que relever le spectre
    void update(float) override {
        if (running_ && app_ && app_->background()) {
            wake();
        }
    }

    bool wantsMainThread() const override { return true; }

    int runMainThread() override {
        std::vector<fb2d::InputEvent> events;
        platform_->present(canvas_, canvas_.bounds());
        while (running_ && !stopRequested_) {
            events.clear();
            // Une image toutes les 16 ms tant qu'un texte défile ou qu'un voyant clignote
            platform_->poll(events, app_->needsFrame() ? 16 : 100);
            for (const fb2d::InputEvent& e : events) {
                switch (e.type) {
                case fb2d::InputEvent::Type::Quit:
                    stopRequested_ = true;
                    break;
                case fb2d::InputEvent::Type::PointerDown: app_->pointerDown(e.x, e.y); break;
                case fb2d::InputEvent::Type::PointerMove: app_->pointerMove(e.x, e.y); break;
                case fb2d::InputEvent::Type::PointerUp: app_->pointerUp(e.x, e.y); break;
                case fb2d::InputEvent::Type::Wheel: app_->wheel(e.x, e.y, e.direction); break;
                case fb2d::InputEvent::Type::Key: app_->key(e.key, e.ctrl); break;
                }
            }
            const double now = nowMs();
            app_->update(now);
            const fb2d::IRect dirty = app_->render(canvas_, now);
            // Rafraîchissement complet chaque seconde : rattrape tout ce qu'un autre programme aurait écrit
            // sur l'écran (console, autre sortie) sans que l'interface le sache
            const bool refresh = now - lastFull_ > 1000.0;
            if (refresh) {
                lastFull_ = now;
                platform_->present(canvas_, canvas_.bounds());
            } else if (!dirty.empty()) {
                platform_->present(canvas_, dirty);
            }
            if (app_->quitRequested()) {
                stopRequested_ = true;
            }
        }
        running_ = false;
        return 0;
    }

    void requestStop() override {
        stopRequested_ = true;
        wake();
    }

    void shutdown() override {
        running_ = false;
        if (app_ && app_->isOn()) {
            app_->deactivate();
        }
        app_.reset();
        platform_.reset();
    }

    bool isRunning() const override { return running_; }
    const char* getName() const override { return "Interface 2D (framebuffer)"; }
    const char* getVersion() const override { return kVersion; }

private:
    // Mode pile : les trois appareils compacts, de la même définition, dans une seule image
    std::unique_ptr<fb2d::Appliance2d> buildPile(const std::filesystem::path& root, std::string finish,
                                                 const fb2d::Request& request, IPlayerEngine* engine,
                                                 std::string& error) {
        std::vector<fb2d::Variant> variants = fb2d::findVariants(root, "cd", finish);
        if (variants.empty()) {
            const std::vector<std::string> finishes = fb2d::findFinishes(root, "cd");
            if (!finishes.empty()) {
                finish = finishes.front();
                variants = fb2d::findVariants(root, "cd", finish);
            }
        }
        std::string why;
        const fb2d::Variant* chosen = fb2d::choosePile(variants, request, why);
        if (!chosen) {
            return nullptr;   // pas d'images de pile : un appareil à la fois
        }
        runtime_log::infof("[FB2D] écran %dx%d, finition %s, %s", request.screenWidth, request.screenHeight,
                           finish.c_str(), why.c_str());
        // Dossier d'un appareil à la même définition que le lecteur de CD
        const auto folderOf = [&](const std::string& device) -> std::filesystem::path {
            for (const fb2d::Variant& v : fb2d::findVariants(root, device, finish)) {
                if (v.compact && v.definition == chosen->definition) {
                    return v.folder;
                }
            }
            return {};
        };
        auto pile = std::make_unique<fb2d::PileAppliance2d>(chosen->width);
        // De haut en bas : USB, tuner, lecteur de CD
        {
            const std::filesystem::path usb = folderOf("usb");
            fb2d::AssetSet faces;
            if (usb.empty() || !faces.load(usb, error)) {
                error = "images de la pile : lecteur USB absent (" + error + ")";
                return nullptr;
            }
#ifdef CDP_FB2D_USB
            auto usbApp = std::make_unique<fb2d::UsbAppliance2d>([this] { wake(); });
            if (!usbApp->load(usb, error)) {
                return nullptr;
            }
            pile->add(std::move(usbApp));
#else
            const std::string fond = faces.description().value("fond", "fond.png");
            pile->add(std::make_unique<fb2d::StillAppliance2d>("usb", faces.width(), faces.height(), faces.image(fond)));
#endif
        }
#ifdef CDP_FB2D_RADIO
        {
            webradio::RadioSetup setup = webradio::loadRadioSetup(cdp::executableDir(), environment("CDPLAT_IN3D_RADIO_FACADE"),
                                                                  environment("CDPLAT_IN3D_RADIO_FINISH"));
            const std::filesystem::path folder = folderOf("tuner_f" + std::to_string(setup.choices.facade));
            if (folder.empty()) {
                error = "images de la pile : tuner absent";
                return nullptr;
            }
            auto tuner = std::make_unique<fb2d::RadioAppliance2d>(std::move(setup), [this] { wake(); });
            if (!tuner->load(folder, error)) {
                return nullptr;
            }
            pile->add(std::move(tuner));
        }
#endif
        {
            const std::filesystem::path folder = folderOf("cd");
            auto player = std::make_unique<fb2d::CdAppliance2d>(*engine, [this] { wake(); });
            if (folder.empty() || !player->load(folder, error)) {
                return nullptr;
            }
            pile->add(std::move(player));
        }
        return pile;
    }

    bool fail(const std::string& message) {
        runtime_log::errorf("[FB2D] %s", message.c_str());
        std::fprintf(stderr, "Interface 2D : %s\n", message.c_str());
        return false;
    }
    void wake() {
        if (platform_) {
            platform_->wake();
        }
    }

    std::unique_ptr<fb2d::Appliance2d> app_;
    std::unique_ptr<fb2d::IPlatform> platform_;
    fb2d::Canvas canvas_;
    double lastFull_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
};

} // namespace

DECLARE_PLUGIN(Fb2dPlugin)
