#include "plugins/common/ui_pack/messages.h"
#include "radio_appliance.h"

#include "camera_projection.h"
#include "gles_core/finish.h"
#include "gles_core/theme.h"
#include "src/runtime_log.h"

#include <cstdio>

namespace radio3d {

RadioAppliance::RadioAppliance(const webradio::RadioSetup& setup, const std::string& textureDir,
                               std::function<void(const std::string&)> requestSwitch,
                               const cdp3d::LayoutRequest& request)
    : setup_(setup), textureDir_(textureDir) {
    FacadeLayout layout;
    if (!readLayout(request, layout, layoutError_)) {
        return;
    }
    layoutError_.clear();
    useLayout(std::move(layout), request);
    engine_ = webradio::makeRadioEngine(setup);
    webradio::RadioHooks hooks;
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    controller_ = std::make_unique<webradio::RadioUiController>(
        *engine_, webradio::RadioSettings{setup.choices.country}, std::move(hooks));
    update(0);
}

RadioAppliance::~RadioAppliance() {
    controller_.reset();   // enregistre l'état tant que le moteur existe
    engine_.reset();
}

bool RadioAppliance::readLayout(const cdp3d::LayoutRequest& request, FacadeLayout& out,
                                std::string& error) const {
    const cdp3d::LayoutShape shape = request.shape;
    // Formats compact (1920 x 300) et portrait (600 x 1024) : mise en page intégrée, la mise en
    // page installée étant au format standard
    const std::string& builtIn = shape == cdp3d::LayoutShape::Compact    ? builtInCompactLayoutJson()
                                 : shape == cdp3d::LayoutShape::Portrait ? builtInPortraitLayoutJson()
                                 : shape == cdp3d::LayoutShape::Wide     ? builtInWideLayoutJson()
                                                                         : builtInLayoutJson();
    const std::string& source =
        shape != cdp3d::LayoutShape::Standard || setup_.layoutJson.empty() ? builtIn : setup_.layoutJson;
    if (!parseFacadeLayout(source, setup_.choices.facade, out, error) &&
        !parseFacadeLayout(builtIn, setup_.choices.facade, out, error)) {
        return false;
    }
    if (shape == cdp3d::LayoutShape::Compact && request.leftHanded) {
        swapBlocks(out);
    }
    // Sans lecteur de CD (Android), la touche CD n'existe pas
    if (!request.disc) {
        out.removeCommands({"cd", "bluetooth"});
    }
    // Écran de proportion quelconque : la mise en page est étendue, sans rien déformer
    out.fitTo(request.target);
    return true;
}

void RadioAppliance::useLayout(FacadeLayout layout, const cdp3d::LayoutRequest& request) {
    RadioStyle style;
    if (!cdp3d::parseFinish(setup_.choices.finish, style.finish)) {
        style.finish = cdp3d::Finish::Champagne;
    }
    cdp3d::themeFinish(style.finish);   // thème choisi dans les Paramètres
    style.textureDir = textureDir_;
    runtime_log::infof("[GLES] %s", cdpack::journalText("journal.tuner.facade_finition",
                                                         {{"facade", std::to_string(setup_.choices.facade)},
                                                          {"finition", cdp3d::finishName(style.finish)}})
                                        .c_str());
    // Les contacts tiennent une référence sur layout_ : ils sont remplacés avec elle
    interaction_.reset();
    renderer_.reset();
    layout_ = std::move(layout);
    request_ = request;
    renderer_ = std::make_unique<RadioRenderer>(layout_, style);
    interaction_ = std::make_unique<RadioInteraction>(layout_);
    signature_.clear();
}

bool RadioAppliance::setLayout(const cdp3d::LayoutRequest& request, cdp3d::Quality quality,
                               std::string& error) {
    const cdp3d::LayoutRequest& now = request_;
    if (!renderer_ || (request.shape == now.shape && request.target.width == now.target.width &&
                       request.target.height == now.target.height && request.disc == now.disc &&
                       request.leftHanded == now.leftHanded)) {
        return true;
    }
    FacadeLayout layout;
    if (!readLayout(request, layout, error)) {
        return false;
    }
    Inputs dropped;   // l'appui en cours portait sur l'ancienne façade
    interaction_->pointerCancel(dropped);
    send(dropped);
    renderer_->destroy();
    useLayout(std::move(layout), request);
    return renderer_->create(quality, error);
}

bool RadioAppliance::valid(std::string& error) const {
    error = layoutError_;
    return controller_ != nullptr;
}

bool RadioAppliance::isOn() const { return controller_ && controller_->isOn(); }

void RadioAppliance::activate() {
    controller_->powerOn(true);
}

// Mise sous tension par le sélecteur de source : ni reprise de la dernière station, ni lecture
void RadioAppliance::activateIdle() {
    controller_->powerOn(false);
}

void RadioAppliance::deactivate() {
    Inputs dropped;   // l'extinction annule de toute façon l'appui en cours
    interaction_->pointerCancel(dropped);
    controller_->powerOff();
    // La sortie audio est rendue avant que l'autre appareil ne l'ouvre
    if (!engine_->release(3000)) {
        runtime_log::warningf("[GLES] %s", cdpack::journalText("journal.tuner.sortie_audio").c_str());
    }
}

bool RadioAppliance::createGraphics(cdp3d::Quality quality, std::string& error) {
    return renderer_->create(quality, error);
}

void RadioAppliance::destroyGraphics() {
    if (renderer_) {
        renderer_->destroy();
    }
}

void RadioAppliance::send(const Inputs& inputs) {
    for (const webradio::RadioInput& input : inputs) {
        runtime_log::verboseEnvf("[GLES] tuner entree %d '%s' %d\n",
                                 static_cast<int>(input.type), input.text.c_str(), input.index);
        controller_->enqueueInput(input);
    }
}

std::string RadioAppliance::commandAt(cdp3d::Point at, const cdp3d::Camera& camera) const {
    return interaction_->hitTest(at, view_, CameraProjection(camera));
}

void RadioAppliance::pointerDown(cdp3d::Point at, const cdp3d::Camera& camera) {
    Inputs out;
    interaction_->pointerDown(at, view_, CameraProjection(camera), out);
    send(out);
}

void RadioAppliance::pointerMove(cdp3d::Point at, const cdp3d::Camera& camera) {
    Inputs out;
    interaction_->pointerMove(at, view_, CameraProjection(camera), out);
    send(out);
}

void RadioAppliance::pointerUp(cdp3d::Point at, const cdp3d::Camera& camera) {
    Inputs out;
    interaction_->pointerUp(at, view_, CameraProjection(camera), out);
    send(out);
}

void RadioAppliance::pointerCancel() {
    Inputs out;
    interaction_->pointerCancel(out);
    send(out);
}

void RadioAppliance::wheel(cdp3d::Point at, int direction, const cdp3d::Camera& camera) {
    Inputs out;
    interaction_->wheel(at, direction, view_, CameraProjection(camera), out);
    send(out);
}

void RadioAppliance::key(const std::string& name, bool ctrl, bool shift) {
    controller_->enqueueInput(
        {webradio::RadioInput::Type::Key, name, 0, ctrl, shift});
}

// Retour / Échap : ferme la recherche, la liste des pays ou des genres, ou l'avis du décodeur
bool RadioAppliance::handleBack() {
    if (!view_.search.visible && !view_.countries.visible && !view_.decoder.visible) {
        return false;
    }
    controller_->enqueueInput({webradio::RadioInput::Type::Key, "Escape", 0, false, false});
    return true;
}

bool RadioAppliance::pointerActive() const { return interaction_->pointerActive(); }

bool RadioAppliance::update(double) {
    controller_->tick(std::chrono::steady_clock::now());
    view_ = controller_->view();
    renderer_->setKnobDrag(interaction_->heldSlider().empty() ? interaction_->heldKnob() : interaction_->heldSlider(), interaction_->knobOffsetDeg());
    // Les valeurs animées en continu (spectre, aiguilles) relèvent de
    // needsFrame() : elles ne comptent pas comme un changement d'écran
    webradio::RadioView still = view_;
    still.spectrum.clear();
    still.vuLeftDb = still.vuRightDb = 0;
    still.dialPosition = 0;
    still.quality = 0;
    std::string signature = still.toJson().dump(
        -1, ' ', false, nlohmann::json::error_handler_t::replace);
    signature += std::to_string(view_.logo.size()) +
                 std::to_string(interaction_->knobOffsetDeg());
    const bool changed = signature != signature_;
    signature_ = std::move(signature);
    return changed;
}

bool RadioAppliance::animating(double) const { return false; }

bool RadioAppliance::needsFrame(double nowMs) const {
    return renderer_->needsFrame(view_, nowMs);
}

void RadioAppliance::render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport,
                            double nowMs) {
    renderer_->render(view_, camera, viewport, nowMs);
}

std::vector<glm::vec3> RadioAppliance::boundingPoints() const {
    return cdp3d::playerBoundingPoints(body_, frontHeight_, {});
}

void RadioAppliance::drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera&,
                                 double nowMs) {
    // Le boîtier d'abord : les fonds des fenêtres, sans profondeur propre, le
    // recouvrent ensuite
    renderer_->drawBody(frame.viewProjection, frame.eye, frame.rotation,
                        cdp3d::playerDepth(body_), body_.bodyColor, body_.bodyRoughness);
    renderer_->draw(view_, frame.viewProjection, frame.eye, frame.rotation, frame.pixelScale,
                    nowMs);
}

std::string RadioAppliance::statistics() const {
    char megabytes[16];
    std::snprintf(megabytes, sizeof(megabytes), "%.1f", renderer_->gpuBytes() / (1024.0 * 1024.0));
    return cdpack::text("debug.statistiques", {{"appels", std::to_string(renderer_->stats().drawCalls)},
                                               {"memoire", megabytes}});
}

bool RadioAppliance::quitRequested() const { return controller_->quitRequested(); }

} // namespace radio3d
