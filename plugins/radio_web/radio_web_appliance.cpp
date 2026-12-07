#include "radio_web_appliance.h"

#include "plugins/common/cover_art_service.h"
#include "plugins/common/web_core/json_args.h"
#include "src/runtime_log.h"

namespace radio2d {

namespace {
// Cadence maximale des envois à la page : aiguilles et analyseur compris
constexpr auto kPushInterval = std::chrono::milliseconds(33);
}

RadioWebAppliance::RadioWebAppliance(const webradio::RadioSetup& setup,
                                     std::function<void(const std::string&)> requestSwitch) {
    const std::string& source =
        setup.layoutJson.empty() ? radio3d::builtInLayoutJson() : setup.layoutJson;
    radio3d::FacadeLayout layout;
    std::string error;
    if (!radio3d::parseFacadeLayout(source, setup.choices.facade, layout, error) &&
        !radio3d::parseFacadeLayout(radio3d::builtInLayoutJson(), setup.choices.facade, layout,
                                    error)) {
        runtime_log::errorf("[WebUI] tuner : %s", error.c_str());
        return;
    }
    model_ = std::make_unique<RadioWebModel>(std::move(layout), setup.choices.finish);
    engine_ = webradio::makeRadioEngine(setup);
    webradio::RadioHooks hooks;
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    controller_ = std::make_unique<webradio::RadioUiController>(
        *engine_, webradio::RadioSettings{setup.choices.country}, std::move(hooks));
}

RadioWebAppliance::~RadioWebAppliance() {
    controller_.reset();
    engine_.reset();
}

void RadioWebAppliance::deactivate() {
    controller_->powerOff();
    if (!engine_->release(3000)) {
        runtime_log::warningf("[WebUI] tuner : sortie audio non liberee a temps");
    }
}

bool RadioWebAppliance::bind(cdpui::WebBridge& bridge) {
    bool ok = bridge.bind("cdp_radio_getLayout", [layout = model_->layoutJson()](
                                                     const std::string&) { return layout; });
    ok = bridge.bind("cdp_radio_pointer", [this](const std::string& args) {
        const nlohmann::json event = cdpui::firstArgument(args);
        model_->pointer(cdpui::textField(event, "phase"),
                        static_cast<float>(cdpui::numberField(event, "x")),
                        static_cast<float>(cdpui::numberField(event, "y")));
        return std::string();
    }) && ok;
    ok = bridge.bind("cdp_radio_wheel", [this](const std::string& args) {
        const nlohmann::json event = cdpui::firstArgument(args);
        model_->wheel(static_cast<float>(cdpui::numberField(event, "x")),
                      static_cast<float>(cdpui::numberField(event, "y")),
                      static_cast<int>(cdpui::numberField(event, "direction")));
        return std::string();
    }) && ok;
    return ok;
}

void RadioWebAppliance::key(const std::string& name, bool ctrl, bool shift) {
    model_->key(name, ctrl, shift);
}

void RadioWebAppliance::update(std::chrono::steady_clock::time_point now,
                               cdpui::WebBridge& bridge, bool shown, bool resend) {
    model_->process(view_, *controller_);
    controller_->tick(now);
    view_ = controller_->view();
    if (!shown || (!resend && now - lastPush_ < kPushInterval)) {
        return;
    }
    // Le logo voyage à part : il ne change qu'avec la station
    if (resend || view_.logo != logo_) {
        logo_ = view_.logo;
        const std::string uri = cdpui::CoverArtService::toDataUri(logo_);
        bridge.pushCover(uri.empty() ? "null" : cdpui::dumpJson(nlohmann::json(uri)));
    }
    std::string state = cdpui::dumpJson(model_->state(view_));
    if (resend || state != lastState_) {
        lastState_ = state;
        lastPush_ = now;
        bridge.pushState(std::move(state));
    }
}

} // namespace radio2d
