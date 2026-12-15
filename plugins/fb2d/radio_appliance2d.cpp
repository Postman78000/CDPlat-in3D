#include "radio_appliance2d.h"

#include "plugins/common/ui_pack/ui_pack.h"
#include "plugins/common/gles_core/cd_tab.h"
#include "core/system_volume.h"

#include <chrono>

namespace fb2d {

RadioAppliance2d::RadioAppliance2d(webradio::RadioSetup setup, std::function<void()> wake)
    : setup_(std::move(setup)), wake_(std::move(wake)) {}

RadioAppliance2d::~RadioAppliance2d() { disconnect(); }

void RadioAppliance2d::disconnect() {
    controller_.reset();   // enregistre l'état tant que le moteur existe
    engine_.reset();
}

bool RadioAppliance2d::load(const std::filesystem::path& assetFolder, std::string& error) {
    if (!assets_.load(assetFolder, error)) {
        return false;
    }
    // Même mise en page que l'export : portrait à trois onglets, puis étendue à la scène de l'image
    const int facade = setup_.choices.facade;
    const bool portrait = assets_.portrait();
    const bool compact = assets_.compact();
    const std::string& builtIn = compact    ? radio3d::builtInCompactLayoutJson()
                                 : portrait ? radio3d::builtInPortraitLayoutJson()
                                            : radio3d::builtInLayoutJson();
    std::string source = portrait || compact ? builtIn : cdpack::sharedText("appareils/tuner/standard.json");
    if (source.empty()) {
        source = builtIn;
    }
    if (portrait) {
        source = cdp3d::withCdTab(source, true, facade).dump();
    }
    if (!radio3d::parseFacadeLayout(source, facade, layout_, error) &&
        !radio3d::parseFacadeLayout(builtIn, facade, layout_, error)) {
        return false;
    }
    if (!compact && assets_.sceneWidth() > 0 && assets_.sceneHeight() > 0) {
        layout_.fitTo({assets_.sceneWidth(), assets_.sceneHeight()});
    }
    if (!tuner_.load(assets_, layout_, error)) {
        return false;
    }
    interaction_ = std::make_unique<radio3d::RadioInteraction>(layout_);
    return true;
}

void RadioAppliance2d::connect(std::function<void(const std::string&)> requestSwitch) {
    if (!backend_) {
        engine_ = webradio::makeRadioEngine(setup_);
        backend_ = engine_.get();
    }
    webradio::RadioHooks hooks;
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    controller_ = std::make_unique<webradio::RadioUiController>(
        *backend_, webradio::RadioSettings{setup_.choices.country}, std::move(hooks));
    update(0);
}

bool RadioAppliance2d::isOn() const { return controller_ && controller_->isOn(); }

void RadioAppliance2d::activate() { controller_->powerOn(true); }

// Mise sous tension par le sélecteur de source : ni reprise de la dernière station, ni lecture
void RadioAppliance2d::activateIdle() { controller_->powerOn(false); }

void RadioAppliance2d::deactivate() {
    radio3d::Inputs dropped;   // l'extinction annule de toute façon l'appui en cours
    interaction_->pointerCancel(dropped);
    controller_->powerOff();
    // La sortie audio est rendue avant que l'autre appareil ne l'ouvre
    if (engine_) {
        engine_->release(3000);
    }
}

cdp3d::Point RadioAppliance2d::toScene(float x, float y) const {
    const float scale = assets_.scale() > 0 ? assets_.scale() : 1.0f;
    return {x / scale, y / scale};
}

void RadioAppliance2d::send(const radio3d::Inputs& inputs) {
    for (const webradio::RadioInput& input : inputs) {
        controller_->enqueueInput(input);
    }
    if (!inputs.empty() && wake_) {
        wake_();
    }
}

std::string RadioAppliance2d::commandAt(float x, float y) const {
    return interaction_->hitTest(toScene(x, y), view_, projection_);
}

void RadioAppliance2d::pointerDown(float x, float y) {
    radio3d::Inputs out;
    interaction_->pointerDown(toScene(x, y), view_, projection_, out);
    send(out);
}

void RadioAppliance2d::pointerMove(float x, float y) {
    radio3d::Inputs out;
    interaction_->pointerMove(toScene(x, y), view_, projection_, out);
    send(out);
}

void RadioAppliance2d::pointerUp(float x, float y) {
    radio3d::Inputs out;
    interaction_->pointerUp(toScene(x, y), view_, projection_, out);
    send(out);
}

void RadioAppliance2d::pointerCancel() {
    radio3d::Inputs out;
    interaction_->pointerCancel(out);
    send(out);
}

void RadioAppliance2d::wheel(float x, float y, int direction) {
    radio3d::Inputs out;
    interaction_->wheel(toScene(x, y), direction, view_, projection_, out);
    send(out);
}

void RadioAppliance2d::key(const std::string& name, bool ctrl) {
    controller_->enqueueInput({webradio::RadioInput::Type::Key, name, 0, ctrl, false});
}

bool RadioAppliance2d::update(double) {
    controller_->tick(std::chrono::steady_clock::now());
    view_ = controller_->view();
    // Les valeurs animées en continu (spectre, aiguilles) relèvent de needsFrame()
    webradio::RadioView still = view_;
    still.spectrum.clear();
    still.vuLeftDb = still.vuRightDb = 0;
    still.dialPosition = 0;
    still.quality = 0;
    std::string signature = still.toJson().dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    const bool changed = signature != signature_;
    signature_ = std::move(signature);
    return changed;
}

IRect RadioAppliance2d::render(Canvas& canvas, double nowMs) {
    return tuner_.update(canvas, view_, nowMs);
}

bool RadioAppliance2d::needsFrame() const { return tuner_.needsFrame(view_); }

bool RadioAppliance2d::quitRequested() const { return controller_ && controller_->quitRequested(); }

} // namespace fb2d
