#pragma once

// Le lecteur de CD dans l'hôte 2D

#include "layout_model.h"
#include "ui_controller.h"
#include "volume_slider.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/host/appliance_web.h"
#include "core/plugin_interface.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace cdpui {

class CdWebAppliance : public cdphost::IApplianceWeb {
public:
    explicit CdWebAppliance(IPlayerEngine& engine) : engine_(engine) {}
    ~CdWebAppliance() override { stop(); }

    // Mise en page et logique d'écran ; false : `error` précise la cause
    bool load(const std::filesystem::path& webRoot, std::function<void(const std::string&)> requestSwitch,
              std::string& error);
    // Reçoit les événements du moteur, une fois la fenêtre prête
    void connect();
    void stop();

    std::string id() const override { return "cd"; }
    bool isOn() const override { return controller_ && controller_->isOn(); }
    void activate() override { controller_->switchOn(); }
    void deactivate() override { controller_->switchOff(); }
    std::string page() const override { return "index.html"; }
    bool bind(WebBridge& bridge) override;
    void update(std::chrono::steady_clock::time_point now, WebBridge& bridge, bool shown,
                bool resend) override;
    void key(const std::string& name, bool ctrl, bool shift) override;
    bool quitRequested() const override { return controller_->quitRequested(); }

private:
    IPlayerEngine& engine_;
    std::unique_ptr<UiController> controller_;
    std::unique_ptr<CoverArtService> cover_;
    std::string layoutReply_;
    std::mutex coverMutex_;
    std::string coverJson_{"null"};
    bool coverChanged_{false};
    std::string lastState_;
    // Curseur de volume : geste calculé ici, sur les valeurs affichées
    std::unique_ptr<VolumeGesture> slider_;
    std::atomic<int> volume_{100};
    std::atomic<bool> volumeEnabled_{false};
    std::chrono::steady_clock::time_point lastSpectrum_{};
    int columns_{16};
    int rows_{12};
    bool stereo_{false};
};

} // namespace cdpui
