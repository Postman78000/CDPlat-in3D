// Hôte de l'interface 2D en framebuffer (issue #34) : plugin chargé par cdplayer (--plugin), sans
// OpenGL ni 3D. Il affiche l'appareil à partir des images exportées par export_2d.
//
// Réglages (environnement ; cdplayer les remplit depuis ses options) :
//   CDPLAT_IN3D_FB2D_ASSETS  dossier de l'export (export_2d) ; un dossier de définition est aussi accepté
//   CDPLAT_IN3D_RESOLUTION   « LxH » ou nom de définition (fhd) : remplace le mode lu sur l'écran
//   CDPLAT_IN3D_ORIENTATION  paysage ou portrait : remplace l'orientation déduite de l'écran
//   CDPLAT_IN3D_FINISH       finition des images (champagne par défaut)
//   CDPLAT_IN3D_SOURCE       appareil affiché au départ : cd (défaut), radio (tuner) ou usb ; ignoré en mode pile.
//                            En mode un appareil à la fois, les touches CD, USB et tuner changent d'appareil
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
#include "switch_appliance2d.h"
#ifdef CDP_FB2D_RADIO
#include "radio_appliance2d.h"
#endif
#ifdef CDP_FB2D_USB
#include "usb_appliance2d.h"
#endif

#include "core/platform_paths.h"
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
        const std::string source = environment("CDPLAT_IN3D_SOURCE");
#ifndef CDP_FB2D_RADIO
        if (source == "radio") {
            return fail("tuner non construit dans cette version");
        }
#endif
#ifndef CDP_FB2D_USB
        if (source == "usb") {
            return fail("lecteur USB non construit dans cette version");
        }
#endif
        std::string finish = environment("CDPLAT_IN3D_FINISH");
        if (finish.empty()) {
            finish = "champagne";
        }
        const std::filesystem::path root = assets;
        const bool single = std::filesystem::exists(root / "description.json");
        std::unique_ptr<fb2d::Appliance2d> app;
        if (!single && fb2d::wantsPile(request)) {
            app = buildPile(root, finish, request, engine, error);
        }
        if (!app && single) {
            // Dossier d'une définition : ce seul appareil
            app = makeAppliance(source.empty() ? "cd" : source, root, engine, error);
        } else if (!app) {
            app = buildSwitch(root, finish, request, source, engine, error);
        }
        if (!app) {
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
        // Le choix d'appareil est traité par la pile ou la bascule ; le reste n'existe pas en 2D
        app_->connect([](const std::string& target) {
            runtime_log::infof("[FB2D] « %s » : pas encore disponible", target.c_str());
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
    // Un appareil (« cd », « radio », « usb ») et ses images ; nul : `error`
    std::unique_ptr<fb2d::Appliance2d> makeAppliance(const std::string& id, const std::filesystem::path& folder,
                                                     IPlayerEngine* engine, std::string& error) {
#ifdef CDP_FB2D_USB
        if (id == "usb") {
            auto usb = std::make_unique<fb2d::UsbAppliance2d>([this] { wake(); });
            if (!usb->load(folder, error)) {
                return nullptr;
            }
            return usb;
        }
#endif
#ifdef CDP_FB2D_RADIO
        if (id == "radio") {
            auto tuner = std::make_unique<fb2d::RadioAppliance2d>(radioSetup(), [this] { wake(); });
            if (!tuner->load(folder, error)) {
                return nullptr;
            }
            return tuner;
        }
#endif
        auto player = std::make_unique<fb2d::CdAppliance2d>(*engine, [this] { wake(); });
        if (!player->load(folder, error)) {
            return nullptr;
        }
        return player;
    }

#ifdef CDP_FB2D_RADIO
    static webradio::RadioSetup radioSetup() {
        return webradio::loadRadioSetup(cdp::executableDir(), environment("CDPLAT_IN3D_RADIO_FACADE"),
                                        environment("CDPLAT_IN3D_RADIO_FINISH"));
    }
#endif

    // Dossier des images d'un appareil dans l'export
    static std::string exportName(const std::string& id) {
#ifdef CDP_FB2D_RADIO
        if (id == "radio") {
            return "tuner_f" + std::to_string(radioSetup().choices.facade);
        }
#endif
        return id;
    }

    // Un appareil à la fois : chacun avec la meilleure image pour l'écran, les touches changent d'appareil
    std::unique_ptr<fb2d::Appliance2d> buildSwitch(const std::filesystem::path& root, const std::string& finish,
                                                   const fb2d::Request& request, const std::string& source,
                                                   IPlayerEngine* engine, std::string& error) {
        const std::string wanted = source.empty() ? "cd" : source;
        auto set = std::make_unique<fb2d::SwitchAppliance2d>(cdp::cacheDir() / "source.json", wanted);
        std::vector<std::string> ids{"cd"};
#ifdef CDP_FB2D_RADIO
        ids.push_back("radio");
#endif
#ifdef CDP_FB2D_USB
        ids.push_back("usb");
#endif
        for (const std::string& id : ids) {
            const std::string device = exportName(id);
            std::string used = finish;
            std::vector<fb2d::Variant> variants = fb2d::findVariants(root, device, used);
            if (variants.empty()) {
                const std::vector<std::string> finishes = fb2d::findFinishes(root, device);
                if (!finishes.empty()) {
                    used = finishes.front();
                    variants = fb2d::findVariants(root, device, used);
                }
            }
            std::string why;
            const fb2d::Variant* chosen = fb2d::chooseVariant(variants, request, why);
            std::unique_ptr<fb2d::Appliance2d> one;
            if (chosen) {
                runtime_log::infof("[FB2D] %s : écran %dx%d, finition %s, %s", device.c_str(), request.screenWidth,
                                   request.screenHeight, used.c_str(), why.c_str());
                one = makeAppliance(id, chosen->folder, engine, why);
            }
            if (one) {
                set->add(std::move(one));
            } else if (id == wanted) {
                error = "aucune image exportée pour « " + device + " » dans " + root.string() + " (" + why + ")";
                return nullptr;
            } else {
                runtime_log::warningf("[FB2D] appareil « %s » absent : %s", device.c_str(), why.c_str());
            }
        }
        return set;
    }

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
