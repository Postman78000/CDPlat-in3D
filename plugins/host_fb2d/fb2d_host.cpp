// Hôte de l'interface 2D en framebuffer (issue #34) : plugin chargé par cdplayer (--plugin), sans
// OpenGL ni 3D. Il affiche l'appareil à partir des images exportées par export_2d.
//
// Réglages (environnement) :
//   CDPLAT_IN3D_FB2D_ASSETS  dossier des images d'une définition (obligatoire pour l'instant)
//   CDPLAT_IN3D_FB2D         « fb » (framebuffer, défaut sous Linux) ou « window » (fenêtre SDL)
//   CDPLAT_IN3D_FB           périphérique du framebuffer (/dev/fb0 par défaut)
#include "cd_appliance2d.h"
#include "platform.h"

#include "core/plugin_interface.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "src/runtime_log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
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
        app_ = std::make_unique<fb2d::CdAppliance2d>(*engine, [this] { wake(); });
        std::string error;
        if (!app_->load(assets, error)) {
            return fail(error);
        }
        const std::string mode = environment("CDPLAT_IN3D_FB2D");
#ifdef __linux__
        const bool window = mode == "window";
#else
        const bool window = true;
#endif
        platform_ = window ? fb2d::makeWindowPlatform(app_->width(), app_->height(), "CDPlat-in3D 2D")
                           : fb2d::makeFramebufferPlatform(environment("CDPLAT_IN3D_FB"));
        if (!platform_ || !platform_->open(error)) {
            return fail(error.empty() ? "sortie d'affichage indisponible" : error);
        }
        canvas_.resize(app_->width(), app_->height());
        app_->connect([](const std::string& target) {
            // Bascule vers le tuner ou le lecteur USB : pas encore disponible en 2D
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

    std::unique_ptr<fb2d::CdAppliance2d> app_;
    std::unique_ptr<fb2d::IPlatform> platform_;
    fb2d::Canvas canvas_;
    double lastFull_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
};

} // namespace

DECLARE_PLUGIN(Fb2dPlugin)
