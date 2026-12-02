#pragma once

// Le tuner dans l'hôte 2D

#include "radio_web_model.h"
#include "plugins/common/host/appliance_web.h"
#include "radio/radio_setup.h"

#include <functional>
#include <memory>
#include <string>

namespace radio2d {

class RadioWebAppliance : public cdphost::IApplianceWeb {
public:
    RadioWebAppliance(const webradio::RadioSetup& setup,
                      std::function<void(const std::string&)> requestSwitch);
    ~RadioWebAppliance() override;
    bool valid() const { return controller_ != nullptr; }

    std::string id() const override { return "radio"; }
    bool isOn() const override { return controller_->isOn(); }
    void activate() override { controller_->powerOn(true); }
    void deactivate() override;
    std::string page() const override { return "radio.html"; }
    bool bind(cdpui::WebBridge& bridge) override;
    void update(std::chrono::steady_clock::time_point now, cdpui::WebBridge& bridge,
                bool shown, bool resend) override;
    void key(const std::string& name, bool ctrl, bool shift) override;
    bool quitRequested() const override { return controller_->quitRequested(); }

private:
    std::unique_ptr<webradio::RadioEngine> engine_;
    std::unique_ptr<webradio::RadioUiController> controller_;
    std::unique_ptr<RadioWebModel> model_;
    webradio::RadioView view_;
    std::string lastState_;
    std::string logo_;
    std::chrono::steady_clock::time_point lastPush_{};
};

} // namespace radio2d
