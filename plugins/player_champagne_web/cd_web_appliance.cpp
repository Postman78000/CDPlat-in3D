#include "plugins/common/ui_pack/delays.h"
#include "cd_web_appliance.h"
#include "plugins/common/bluetooth/bluetooth_picker.h"

#include "plugins/common/ui_support.h"
#include "plugins/common/web_core/json_args.h"
#include "src/runtime_log.h"

#include <cstdlib>
#include <cstring>

namespace cdpui {

namespace {

constexpr const char* kVersion = "3.0.0";

bool environmentFlag(const char* name) {
    const char* value = std::getenv(name);
    return value && *value && std::strcmp(value, "0") != 0;
}

} // namespace

bool CdWebAppliance::load(const std::filesystem::path& webRoot,
                          std::function<void(const std::string&)> requestSwitch,
                          std::string& error) {
    const std::string layoutText = readTextFile(webRoot / "assets" / "ressources.json");
    LayoutModel layout;
    const nlohmann::json layoutJson = nlohmann::json::parse(layoutText, nullptr, false);
    if (!LayoutModel::parse(layoutText, layout) || !layoutJson.is_object()) {
        error = "invalid assets/ressources.json";
        return false;
    }
    layoutReply_ = dumpJson(
        {{"layout", layoutJson}, {"assetsBase", "assets/"}, {"version", kVersion}});
    cover_ = std::make_unique<CoverArtService>([this](const std::string& image) {
        const std::string uri = CoverArtService::toDataUri(image);
        std::lock_guard<std::mutex> lock(coverMutex_);
        coverJson_ = uri.empty() ? "null" : dumpJson(nlohmann::json(uri));
        coverChanged_ = true;
    });
    UiHooks hooks;
    hooks.savePin = saveInputPin;
    hooks.preferredBluetoothAddress = preferredOutputDevice;
    hooks.requestCover = [this](const std::string& id, const std::string& artist,
                                const std::string& album) { cover_->request(id, artist, album); };
    hooks.clearCover = [this] { cover_->clear(); };
    hooks.log = [](const std::string& message) {
        runtime_log::errorf("[WebUI] %s", message.c_str());
    };
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    slider_ = std::make_unique<VolumeGesture>(layout.slider);
    columns_ = layout.equalizerColumns;
    rows_ = layout.equalizerRows;
    stereo_ = layout.equalizerStereo;
    controller_ = std::make_unique<UiController>(engine_, std::move(layout), std::move(hooks),
                                                 environmentFlag("CDPLAT_IN3D_VERBOSE"));
    return true;
}

void CdWebAppliance::connect() {
    engine_.configureSpectrum(columns_, stereo_, rows_);
    cdpbt::Hub::instance().bind(&engine_);
    cdpbt::Hub::instance().setPreferredOutput(cdpui::preferredOutputDevice);
    engine_.setEventCallback([this](const PlayerEvent& event) {
        controller_->enqueueEvent(event);
        cdpbt::Hub::instance().publish(event);
    });
}

void CdWebAppliance::stop() {
    if (cover_) {
        cover_->stop();
    }
}

bool CdWebAppliance::bind(WebBridge& bridge) {
    using Type = UiInput::Type;
    bool ok = bridge.bind("cdp_getLayout",
                          [this](const std::string&) { return layoutReply_; });

    ok = bridge.bind("cdp_pointer", [this](const std::string& args) {
        const nlohmann::json event = firstArgument(args);
        const std::string phase = textField(event, "phase");
        const Type type = phase == "down" ? Type::PointerDown
                          : phase == "up" ? Type::PointerUp
                                          : Type::PointerCancel;
        controller_->enqueueInput(UiInput{type, textField(event, "target"), 0, false});
        return std::string();
    }) && ok;

    // Curseur de volume : positions de la scène, « down », « move », « up », « cancel »
    // ou « wheel »
    ok = bridge.bind("cdp_slider", [this](const std::string& args) {
        const nlohmann::json event = firstArgument(args);
        const std::string phase = textField(event, "phase");
        const float x = static_cast<float>(numberField(event, "x"));
        const float y = static_cast<float>(numberField(event, "y"));
        std::vector<UiInput> out;
        if (phase == "down") {
            slider_->down(x, y, volume_, volumeEnabled_, out);
        } else if (phase == "move") {
            slider_->move(y, out);
        } else if (phase == "wheel") {
            slider_->wheel(x, y, static_cast<int>(numberField(event, "direction")), volumeEnabled_,
                           out);
        } else {
            slider_->release();
        }
        for (const UiInput& input : out) {
            controller_->enqueueInput(input);
        }
        return std::string();
    }) && ok;

    ok = bridge.bind("cdp_popup", [this](const std::string& args) {
        const nlohmann::json event = firstArgument(args);
        const std::string popup = textField(event, "popup");
        const std::string action = textField(event, "action");
        if (popup == "bt" && action == "select") {
            controller_->enqueueInput(UiInput{
                Type::BtSelect, "", static_cast<int>(numberField(event, "index")), false});
        } else if (popup == "bt" && action == "scroll") {
            controller_->enqueueInput(UiInput{
                Type::BtScroll, "", static_cast<int>(numberField(event, "delta")), false});
        } else if (popup == "pin") {
            controller_->enqueueInput(UiInput{Type::PinKey, textField(event, "key"), 0, false});
        } else if (popup == "ir") {
            controller_->enqueueInput(UiInput{
                action == "validate" ? Type::IrValidate : Type::IrCancel, "", 0, false});
        }
        return std::string();
    }) && ok;
    return ok;
}

void CdWebAppliance::key(const std::string& name, bool ctrl, bool) {
    controller_->enqueueInput(UiInput{UiInput::Type::Key, name, 0, ctrl});
}

void CdWebAppliance::update(std::chrono::steady_clock::time_point now, WebBridge& bridge,
                            bool shown, bool resend) {
    controller_->tick(now);
    if (!shown) {
        return;
    }
    const nlohmann::json viewModel = controller_->viewModel();
    volume_ = viewModel["volume"]["value"].get<int>();
    volumeEnabled_ = viewModel["volume"]["enabled"].get<bool>();
    std::string state = dumpJson(viewModel);
    if (resend || state != lastState_) {
        lastState_ = state;
        bridge.pushState(std::move(state));
    }
    {
        std::lock_guard<std::mutex> lock(coverMutex_);
        if (resend || coverChanged_) {
            coverChanged_ = false;
            bridge.pushCover(coverJson_);
        }
    }
    if (viewModel["power"].get<bool>() && now - lastSpectrum_ >= cdpack::delays().cd.spectrum) {
        lastSpectrum_ = now;
        bridge.pushSpectrum(dumpJson(nlohmann::json(engine_.getSpectrumLevels())));
    }
}

} // namespace cdpui
