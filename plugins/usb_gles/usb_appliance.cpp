#include "usb_appliance.h"
#include "plugins/common/ui_pack/messages.h"

#include "camera_projection.h"
#include "src/runtime_log.h"

#include "gles_core/finish.h"

#include <cstdio>

namespace usb3d {

UsbAppliance::UsbAppliance(cdp3d::Finish finish, const std::string& textureDir,
                           std::function<void(const std::string&)> requestSwitch,
                           std::function<void()> wake, const std::string& decoderMessages,
                           const cdp3d::LayoutRequest& request)
    : finish_(finish), textureDir_(textureDir) {
    usbsurf::FacadeLayout layout;
    if (!readLayout(request, layout, layoutError_)) {
        return;
    }
    useLayout(std::move(layout), request);
    keyShow_.configure(layout_.sequence);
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
    runtime_->followAlbumGenre();   // l'égaliseur se retouche dans la fenêtre de l'hôte 3D
    runtime_->start(std::move(hooks));
    runtime_->controller().askContactIfNeeded();   // première mise en marche d'Android (EF-COV-10)
    update(0);
}

UsbAppliance::~UsbAppliance() {
    runtime_.reset();   // enregistre la reprise tant que le moteur existe
}

bool UsbAppliance::valid(std::string& error) const {
    error = layoutError_.empty() ? runtimeError_ : layoutError_;
    return runtime_ != nullptr && renderer_ != nullptr;
}

bool UsbAppliance::readLayout(const cdp3d::LayoutRequest& request, usbsurf::FacadeLayout& out,
                              std::string& error) const {
    const cdp3d::LayoutShape shape = request.shape;
    // Format compact (cahier « Format compact et mode pile ») : 1920 x 300, blocs échangés pour
    // un utilisateur gaucher ; format portrait (cahier Android) : 600 x 1024
    const std::string& layoutJson = shape == cdp3d::LayoutShape::Compact    ? usbsurf::builtInCompactLayoutJson()
                                    : shape == cdp3d::LayoutShape::Portrait ? usbsurf::builtInPortraitLayoutJson()
                                    : shape == cdp3d::LayoutShape::Wide     ? usbsurf::builtInWideLayoutJson()
                                                                            : usbsurf::builtInLayoutJson();
    if (!usbsurf::parseFacadeLayout(layoutJson, out, error)) {
        return false;
    }
    if (shape == cdp3d::LayoutShape::Compact && request.leftHanded) {
        usbsurf::swapBlocks(out);
    }
    // Sans lecteur de CD (Android), la touche de bascule vers le CD n'existe pas
    if (!request.disc) {
        out.removeCommands({"switch:cd", "bluetooth"});
    }
    usbsurf::applyFinishControls(out, cdp3d::finishName(finish_));
    // Écran de proportion quelconque : la mise en page est étendue, sans rien déformer
    out.fitTo(request.target);
    return true;
}

void UsbAppliance::useLayout(usbsurf::FacadeLayout layout, const cdp3d::LayoutRequest& request) {
    UsbStyle style;
    style.finish = finish_;
    style.textureDir = textureDir_;
    // Les contacts tiennent une référence sur layout_ : ils sont remplacés avec elle
    interaction_.reset();
    renderer_.reset();
    layout_ = std::move(layout);
    request_ = request;
    renderer_ = std::make_unique<UsbRenderer>(layout_, style);
    interaction_ = std::make_unique<usbsurf::UsbInteraction>(layout_);
    signature_.clear();
}

bool UsbAppliance::setLayout(const cdp3d::LayoutRequest& request, cdp3d::Quality quality,
                             std::string& error) {
    const cdp3d::LayoutRequest& now = request_;
    if (!renderer_ || (request.shape == now.shape && request.target.width == now.target.width &&
                       request.target.height == now.target.height && request.disc == now.disc &&
                       request.leftHanded == now.leftHanded)) {
        return true;
    }
    usbsurf::FacadeLayout layout;
    if (!readLayout(request, layout, error)) {
        return false;
    }
    usbsurf::Inputs dropped;   // l'appui en cours portait sur l'ancienne façade
    interaction_->pointerCancel(dropped);
    if (runtime_) {
        send(dropped);
    }
    renderer_->destroy();
    useLayout(std::move(layout), request);
    return renderer_->create(quality, error);
}

bool UsbAppliance::isOn() const { return runtime_ && runtime_->controller().isOn(); }

void UsbAppliance::activate() {
    keyShow_.settle();
    runtime_->controller().powerOn(true);
    displayed_ = true;
}

void UsbAppliance::activateIdle() {
    keyShow_.settle();
    runtime_->controller().powerOn(false);   // aucune proposition de reprise : rien ne démarre
    displayed_ = true;
}

void UsbAppliance::deactivate() {
    displayed_ = false;
    keyShow_.settle();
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

std::string UsbAppliance::commandAt(cdp3d::Point at, const cdp3d::Camera& camera) const {
    return interaction_->hitTest(at, view_, CameraProjection(camera));
}

void UsbAppliance::pointerDown(cdp3d::Point at, const cdp3d::Camera& camera) {
    if (keyShow_.skip(now_)) {
        return;
    }
    usbsurf::Inputs out;
    interaction_->pointerDown(at, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::pointerMove(cdp3d::Point at, const cdp3d::Camera& camera) {
    if (keyShow_.running(now_)) {
        return;
    }
    usbsurf::Inputs out;
    interaction_->pointerMove(at, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::pointerUp(cdp3d::Point at, const cdp3d::Camera& camera) {
    if (keyShow_.running(now_)) {
        return;
    }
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
    if (keyShow_.skip(now_)) {
        return;
    }
    usbsurf::Inputs out;
    interaction_->wheel(at, direction, view_, CameraProjection(camera), out);
    send(out);
}

void UsbAppliance::key(const std::string& name, bool ctrl, bool shift) {
    if (keyShow_.skip(now_)) {
        return;
    }
    runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, name, 0, ctrl, shift});
}

// Retour / Échap : ferme la liste, la navigation ou l'aide ouverte
bool UsbAppliance::handleBack() {
    switch (view_.screen) {
        case cdpusb::Screen::Navigation:
        case cdpusb::Screen::SourceSelect:
        case cdpusb::Screen::SourceMenu:
        case cdpusb::Screen::Rename:
        case cdpusb::Screen::DecoderHelp:
        case cdpusb::Screen::Bluetooth:
        case cdpusb::Screen::Carousel:
            runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, "Escape", 0, false, false});
            return true;
        default:
            return false;
    }
}

bool UsbAppliance::pointerActive() const { return interaction_->pointerActive(); }

bool UsbAppliance::update(double nowMs) {
    now_ = nowMs;
    runtime_->controller().tick(std::chrono::steady_clock::now());
    view_ = runtime_->controller().view();
    followKey(nowMs);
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

void UsbAppliance::followKey(double nowMs) {
    // La clé USB et son animation d'insertion et de retrait ne sont plus affichées : la clé est
    // toujours traitée comme absente de la scène (le port reste visible)
    keyShow_.update(nowMs, false, std::string(), std::string(), false);
}

usbsurf::KeyPose UsbAppliance::keyPose(double nowMs) const {
    usbsurf::KeyPose pose = keyShow_.pose(nowMs);
    // En veille, la clé reste branchée mais sa LED est éteinte
    pose.ledOn = pose.ledOn && (keyShow_.running(nowMs) || view_.power);
    return pose;
}

bool UsbAppliance::ownSequence(double nowMs, float& recoil, bool& returning) const {
    if (!keyShow_.running(nowMs)) {
        return false;
    }
    recoil = keyShow_.recoil(nowMs);
    returning = keyShow_.returning(nowMs);
    return true;
}

bool UsbAppliance::ownAngles(float& yawDeg, float& pitchDeg) const {
    yawDeg = layout_.sequence.yawDeg;
    pitchDeg = layout_.sequence.pitchDeg;
    return true;
}

bool UsbAppliance::animating(double nowMs) const { return keyShow_.running(nowMs); }

bool UsbAppliance::needsFrame(double nowMs) const {
    return renderer_->needsFrame(view_, nowMs) ||
           (view_.power && view_.screen == cdpusb::Screen::Playing && !view_.paused);
}

void UsbAppliance::render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport,
                          double nowMs) {
    renderer_->setKey(keyPose(nowMs), keyShow_.name());
    renderer_->render(view_, camera, viewport, nowMs);
}

void UsbAppliance::drawOverlay(const cdp3d::Viewport& viewport, double nowMs) {
    // Le carrousel remplit la fenêtre : ses contacts et son dessin partagent la même zone
    const usbsurf::Rect area = usbsurf::visibleArea(viewport.scale, viewport.offsetX, viewport.offsetY,
                                                    static_cast<float>(viewport.windowWidth),
                                                    static_cast<float>(viewport.windowHeight));
    interaction_->setCarouselArea(area);
    renderer_->drawOverlay(view_, area, viewport.windowWidth, viewport.windowHeight, nowMs);
}

bool UsbAppliance::overlayOpen() const {
    return view_.power && view_.screen == cdpusb::Screen::Carousel;
}

std::vector<glm::vec3> UsbAppliance::boundingPoints() const {
    std::vector<glm::vec3> points = cdp3d::playerBoundingPoints(body_, frontHeight_, {});
    if (keyShow_.running(now_)) {
        // La clé arrive de loin : elle doit rester à l'écran
        const std::vector<glm::vec3> key = renderer_->keyPoints();
        points.insert(points.end(), key.begin(), key.end());
    }
    return points;
}

void UsbAppliance::drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera&, double nowMs) {
    renderer_->setKey(keyPose(nowMs), keyShow_.name());
    renderer_->drawBody(frame.viewProjection, frame.eye, frame.rotation, cdp3d::playerDepth(body_),
                        body_.bodyColor, body_.bodyRoughness);
    renderer_->draw(view_, frame.viewProjection, frame.eye, frame.rotation, frame.pixelScale, nowMs);
}

std::string UsbAppliance::statistics() const {
    char megabytes[16];
    std::snprintf(megabytes, sizeof(megabytes), "%.1f", renderer_->gpuBytes() / (1024.0 * 1024.0));
    return cdpack::text("debug.statistiques", {{"appels", std::to_string(renderer_->stats().drawCalls)},
                                               {"memoire", megabytes}});
}

bool UsbAppliance::quitRequested() const { return runtime_->controller().quitRequested(); }

} // namespace usb3d
