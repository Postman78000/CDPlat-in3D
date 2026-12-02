#include "usb_appliance.h"

#include "camera_projection.h"
#include "src/runtime_log.h"

#include <cstdio>

namespace usb3d {

UsbAppliance::UsbAppliance(cdp3d::Finish finish, const std::string& textureDir,
                           std::function<void(const std::string&)> requestSwitch,
                           std::function<void()> wake, const std::string& decoderMessages) {
    if (!usbsurf::parseFacadeLayout(usbsurf::builtInLayoutJson(), layout_, layoutError_)) {
        return;
    }
    UsbStyle style;
    style.finish = finish;
    style.textureDir = textureDir;
    renderer_ = std::make_unique<UsbRenderer>(layout_, style);
    interaction_ = std::make_unique<usbsurf::UsbInteraction>(layout_);
    runtime_ = cdpusb::UsbRuntime::create(runtimeError_, decoderMessages);
    if (!runtime_) {
        return;
    }
    for (const std::string& warning : runtime_->warnings()) {
        runtime_log::warningf("[USB] %s", warning.c_str());
    }
    cdpusb::UsbHooks hooks;
    hooks.switchTo = std::move(requestSwitch);
    hooks.wake = std::move(wake);
    runtime_->start(std::move(hooks));
    update(0);
}

UsbAppliance::~UsbAppliance() {
    runtime_.reset();   // enregistre la reprise tant que le moteur existe
}

bool UsbAppliance::valid(std::string& error) const {
    error = layoutError_.empty() ? runtimeError_ : layoutError_;
    return runtime_ != nullptr && renderer_ != nullptr;
}

bool UsbAppliance::isOn() const { return runtime_ && runtime_->controller().isOn(); }

void UsbAppliance::activate() {
    runtime_->controller().powerOn(true);
}

void UsbAppliance::deactivate() {
    usbsurf::Inputs dropped;   // l'extinction annule de toute façon l'appui en cours
    interaction_->pointerCancel(dropped);
    // Lecture arrêtée, reprise enregistrée et sortie audio libérée avant que l'autre
    // appareil ne l'ouvre
    runtime_->controller().powerOff();
}

bool UsbAppliance::createGraphics(cdp3d::Quality quality, std::string& error) {
    return renderer_->create(quality, error);
}

void UsbAppliance::destroyGraphics() {
    if (renderer_) {
        renderer_->destroy();
    }
}

void UsbAppliance::send(const usbsurf::Inputs& inputs) {
    for (const cdpusb::UsbInput& input : inputs) {
        runtime_->controller().enqueueInput(input);
    }
}

void UsbAppliance::pointerDown(cdp3d::Point at, const cdp3d::Camera& camera) {
    usbsurf::Inputs out;
    interaction_->pointerDown(at, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::pointerMove(cdp3d::Point at, const cdp3d::Camera& camera) {
    usbsurf::Inputs out;
    interaction_->pointerMove(at, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::pointerUp(cdp3d::Point at, const cdp3d::Camera& camera) {
    usbsurf::Inputs out;
    interaction_->pointerUp(at, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::pointerCancel() {
    usbsurf::Inputs out;
    interaction_->pointerCancel(out);
    send(out);
}

void UsbAppliance::wheel(cdp3d::Point at, int direction, const cdp3d::Camera& camera) {
    usbsurf::Inputs out;
    interaction_->wheel(at, direction, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::key(const std::string& name, bool ctrl, bool shift) {
    runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, name, 0, ctrl, shift});
}

bool UsbAppliance::pointerActive() const { return interaction_->pointerActive(); }

bool UsbAppliance::update(double) {
    runtime_->controller().tick(std::chrono::steady_clock::now());
    view_ = runtime_->controller().view();
    // Les valeurs animées en continu (spectre, temps) relèvent de needsFrame() : elles ne
    // comptent pas comme un changement d'écran
    cdpusb::UsbView still = view_;
    still.spectrum.clear();
    still.position = std::floor(still.position);
    std::string signature =
        still.toJson().dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    signature += std::to_string(interaction_->sliderHeld());
    const bool changed = signature != signature_;
    signature_ = std::move(signature);
    return changed;
}

bool UsbAppliance::animating(double) const { return false; }

bool UsbAppliance::needsFrame(double nowMs) const {
    return renderer_->needsFrame(view_, nowMs) ||
           (view_.power && view_.screen == cdpusb::Screen::Playing && !view_.paused);
}

void UsbAppliance::render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport,
                          double nowMs) {
    renderer_->render(view_, camera, viewport, nowMs);
}

std::vector<glm::vec3> UsbAppliance::boundingPoints() const {
    return cdp3d::playerBoundingPoints(body_, frontHeight_, {});
}

void UsbAppliance::drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera&, double nowMs) {
    renderer_->drawBody(frame.viewProjection, frame.eye, frame.rotation, cdp3d::playerDepth(body_),
                        body_.bodyColor, body_.bodyRoughness);
    renderer_->draw(view_, frame.viewProjection, frame.eye, frame.rotation, frame.pixelScale, nowMs);
}

std::string UsbAppliance::statistics() const {
    char line[96];
    std::snprintf(line, sizeof(line), "%d appels  %.1f Mo", renderer_->stats().drawCalls,
                  renderer_->gpuBytes() / (1024.0 * 1024.0));
    return line;
}

bool UsbAppliance::quitRequested() const { return runtime_->controller().quitRequested(); }

} // namespace usb3d
