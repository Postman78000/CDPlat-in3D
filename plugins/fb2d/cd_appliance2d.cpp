#include "cd_appliance2d.h"

#include "cover_image.h"
#include "plugins/player_champagne_gles/core/cd_layout.h"

#include "plugins/common/bluetooth/bluetooth_picker.h"
#include "plugins/common/ui_pack/delays.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "plugins/common/ui_support.h"
#include "core/platform_paths.h"
#include "src/runtime_log.h"

#include <cstdlib>

using cdpui::UiInput;

namespace fb2d {

CdAppliance2d::CdAppliance2d(IPlayerEngine& engine, std::function<void()> wake)
    : engine_(engine), wake_(std::move(wake)) {}

CdAppliance2d::~CdAppliance2d() { disconnect(); }

void CdAppliance2d::disconnect() {
    if (cover_) {
        cover_->stop();
    }
}

bool CdAppliance2d::load(const std::filesystem::path& assetFolder, std::string& error) {
    // Le format de l'image décide de la mise en page : compact (pile) ou standard
    std::string loadError;
    if (!assets_.load(assetFolder, loadError)) {
        error = loadError;
        return false;
    }
    const std::string resourceFile = assets_.compact() ? "appareils/cd/compact.json" : "appareils/cd/standard.json";
    const std::string text = cdpack::sharedText(resourceFile);
    if (text.empty()) {
        error = resourceFile + " introuvable dans le pack d'interface";
        return false;
    }
    if (!cdpui::LayoutModel::parse(text, model_)) {
        error = resourceFile + " invalide";
        return false;
    }
    std::string detail;
    if (!cdp3d::parseSceneResources(text, layout_, config_, detail)) {
        error = "section scene3d invalide : " + detail;
        return false;
    }
    // Même mise en page que l'export : portrait, finition, puis étendue à la scène de l'image
    // (scène = format de la mise en page ajustée, écrit dans description.json)
    if (assets_.portrait()) {
        cdp3d::makeCdPortrait(layout_, config_);
    }
    cdp3d::applyFinishControls(layout_, config_);
    if (!assets_.compact() && assets_.sceneWidth() > 0 && assets_.sceneHeight() > 0) {
        cdp3d::fitCdLayout(layout_, config_, {assets_.sceneWidth(), assets_.sceneHeight()});
    }
    if (!view_.load(assets_, layout_, config_.equalizerDecayMs, error)) {
        return false;
    }
    camera_ = cdp3d::Camera(config_.camera, config_.format);
    interaction_ = std::make_unique<cdp3d::Interaction>(layout_, config_);
    return true;
}

void CdAppliance2d::connect(std::function<void(const std::string&)> requestSwitch) {
    cdpui::UiHooks hooks;
    hooks.savePin = cdpui::saveInputPin;
    hooks.preferredBluetoothAddress = cdpui::preferredOutputDevice;
    // Pochette : décodée sur le thread du service, posée dans la façade par le thread de l'interface
    cover_ = std::make_unique<cdpui::CoverArtService>([this](const std::string& bytes) {
        const IRect size = view_.coverRect();
        Image image = bytes.empty() ? Image() : decodeCover(bytes, size.w, size.h);
        {
            std::lock_guard<std::mutex> lock(sharedMutex_);
            pendingCover_ = std::move(image);
            coverChanged_ = true;
        }
        wake_();
    });
    hooks.requestCover = [this](const std::string& id, const std::string& artist, const std::string& album) {
        cover_->request(id, artist, album);
    };
    hooks.clearCover = [this] { cover_->clear(); };
    hooks.log = [](const std::string& message) { runtime_log::errorf("[FB2D] %s", message.c_str()); };
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    const char* verbose = std::getenv("CDPLAT_IN3D_VERBOSE");
    controller_ = std::make_unique<cdpui::UiController>(
        engine_, model_, std::move(hooks), verbose && std::string(verbose) != "0");
    // Pas de tiroir animé : détection du disque dès la mise sous tension
    engine_.configureSpectrum(model_.equalizerColumns, model_.equalizerStereo, model_.equalizerRows);
    cdpbt::Hub::instance().bind(&engine_);
    cdpbt::Hub::instance().setPreferredOutput(cdpui::preferredOutputDevice);
    engine_.setEventCallback([this](const PlayerEvent& event) {
        controller_->enqueueEvent(event);
        cdpbt::Hub::instance().publish(event);
        wake_();
    });
}

bool CdAppliance2d::isOn() const { return controller_ && controller_->isOn(); }

void CdAppliance2d::activate() { controller_->switchOn(); }

void CdAppliance2d::deactivate() {
    pointerCancel();
    controller_->switchOff();
}

cdp3d::Point CdAppliance2d::toScene(float x, float y) const {
    const float scale = assets_.scale() > 0 ? assets_.scale() : 1.0f;
    return {x / scale, y / scale};
}

void CdAppliance2d::send(const std::vector<UiInput>& inputs) {
    for (const UiInput& input : inputs) {
        controller_->enqueueInput(input);
    }
}

void CdAppliance2d::pointerDown(float x, float y) {
    std::vector<UiInput> out;
    interaction_->pointerDown(toScene(x, y), state_, camera_, out);
    state_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance2d::pointerMove(float x, float y) {
    std::vector<UiInput> out;
    interaction_->pointerMove(toScene(x, y), camera_, out);
    state_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance2d::pointerUp(float x, float y) {
    std::vector<UiInput> out;
    interaction_->pointerUp(toScene(x, y), state_, camera_, out);
    state_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance2d::pointerCancel() {
    std::vector<UiInput> out;
    interaction_->pointerCancel(out);
    state_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance2d::wheel(float x, float y, int direction) {
    std::vector<UiInput> out;
    interaction_->wheel(toScene(x, y), direction, state_, camera_, out);
    send(out);
}

void CdAppliance2d::key(const std::string& name, bool ctrl) {
    send({UiInput{UiInput::Type::Key, name, 0, ctrl}});
}

std::string CdAppliance2d::commandAt(float x, float y) const {
    return interaction_->hitTest(toScene(x, y), state_, camera_);
}

bool CdAppliance2d::update(double) {
    controller_->tick(std::chrono::steady_clock::now());
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(sharedMutex_);
        if (coverChanged_) {
            view_.setCover(std::move(pendingCover_));
            coverChanged_ = false;
            changed = true;
        }
    }
    nlohmann::json model = controller_->viewModel();
    if (model == lastModel_) {
        return changed;
    }
    state_ = cdp3d::ViewState::fromJson(model);
    state_.sliderHeld = interaction_->sliderHeld();
    lastModel_ = std::move(model);
    powered_ = state_.power;
    return true;
}

IRect CdAppliance2d::render(Canvas& canvas, double nowMs) {
    std::vector<int> levels;
    {
        std::lock_guard<std::mutex> lock(sharedMutex_);
        levels = spectrum_;
    }
    return view_.update(canvas, state_, interaction_->pressed(), levels, nowMs);
}

bool CdAppliance2d::needsFrame() const { return view_.needsFrame(state_); }

bool CdAppliance2d::quitRequested() const { return controller_->quitRequested(); }

bool CdAppliance2d::background() {
    if (!powered_) {
        return false;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - lastSpectrum_ < cdpack::delays().cd.spectrum) {
        return false;
    }
    lastSpectrum_ = now;
    std::vector<int> levels = engine_.getSpectrumLevels();
    std::lock_guard<std::mutex> lock(sharedMutex_);
    if (levels == spectrum_) {
        return false;
    }
    spectrum_ = std::move(levels);
    return true;
}

} // namespace fb2d
