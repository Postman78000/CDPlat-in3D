#include "plugins/common/ui_pack/delays.h"
#include "plugins/common/ui_pack/messages.h"
#include "cd_appliance.h"
#include "plugins/common/bluetooth/bluetooth_picker.h"

#include "gles_core/finish.h"
#include "gles_core/ui_settings.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "plugins/common/ui_support.h"

#include "core/display_settings.h"
#include "core/platform_paths.h"
#include "src/runtime_log.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb_image.h>
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace fs = std::filesystem;
using cdpui::UiInput;

namespace cdp3d {

namespace {


std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool environmentFlag(const char* name) {
    const std::string value = environment(name);
    return !value.empty() && value != "0";
}

// Pochette décodée et recadrée dans un carré de 512, proportions conservées
ImageData decodeCover(const std::string& bytes) {
    ImageData result;
    int width = 0, height = 0, channels = 0;
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    const int size = static_cast<int>(bytes.size());
    // Limite de taille avant décodage : l'image vient du réseau
    if (!stbi_info_from_memory(data, size, &width, &height, &channels) || width <= 0 ||
        height <= 0 || width > 6000 || height > 6000) {
        return result;
    }
    stbi_uc* pixels = stbi_load_from_memory(data, size, &width, &height, &channels, 4);
    if (!pixels) {
        return result;
    }
    constexpr int kSide = 512;
    const double fit = std::min(static_cast<double>(kSide) / width,
                                static_cast<double>(kSide) / height);
    const int w = std::max(1, static_cast<int>(std::lround(width * fit)));
    const int h = std::max(1, static_cast<int>(std::lround(height * fit)));
    result.resize(kSide, kSide);
    stbir_resize_uint8_srgb(pixels, width, height, 0, result.at((kSide - w) / 2, (kSide - h) / 2),
                            w, h, kSide * 4, STBIR_RGBA);
    stbi_image_free(pixels);
    return result;
}

} // namespace

CdAppliance::CdAppliance(IPlayerEngine& engine, std::function<void()> wake)
    : engine_(engine), wake_(std::move(wake)) {}

CdAppliance::~CdAppliance() { disconnect(); }

bool CdAppliance::load(std::string& error) {
    // Réglages d'affichage (cahier « Format compact et mode pile ») : écran 16/9 ou 16/10 -> mode
    // pile, appareils compacts ; écran 4/3 -> format standard. CDPLAT_IN3D_FORMAT=compact force
    // le format compact (essais)
    std::vector<std::string> warnings;
    const cdp::DisplaySettings display = cdp::loadDisplaySettings("", "", warnings);
    for (const std::string& warning : warnings) {
        runtime_log::infof("[GLES] %s", cdpack::journalText("journal.cd.affichage", {{"detail", warning}}).c_str());
    }
    const bool compact =
        environment("CDPLAT_IN3D_FORMAT") == "compact" || display.mode() == cdp::DisplayMode::Stack;
    // Mise en page et textures : lues dans le pack d'interface
    const std::string resourceFile = compact ? "appareils/cd/compact.json" : "appareils/cd/standard.json";
    const std::string text = cdpack::sharedText(resourceFile);
    std::string detail;
    if (text.empty()) {
        error = resourceFile + " introuvable dans le pack d'interface";
        return false;
    }
    if (!cdpui::LayoutModel::parse(text, model_)) {
        error = resourceFile + " invalide";
        return false;
    }
    if (!parseSceneResources(text, layout_, config_, detail)) {
        error = "section scene3d invalide : " + detail;
        return false;
    }
    if (compact) {
        // Main gauche : les afficheurs passent à gauche, les commandes à droite
        leftHanded_ = display.hand == cdp::Hand::Left;
        if (leftHanded_) {
            swapBlocks(layout_, config_);
        }
        runtime_log::infof("[GLES] %s",
                           cdpack::journalText("journal.cd.format_compact",
                                               {{"largeur", std::to_string(static_cast<int>(config_.format.width))},
                                                {"hauteur", std::to_string(static_cast<int>(config_.format.height))},
                                                {"main", cdp::toString(display.hand)}})
                               .c_str());
    }
    config_.finish = resolveFinish(environment("CDPLAT_IN3D_FINISH"),
                                   installedFinishFile(cdp::executableDir()));
    config_.textureDir = kFinishTextureFolder;
    applyFinishControls(layout_, config_);
    runtime_log::infof("[GLES] %s", cdpack::journalText("journal.cd.finition", {{"nom", finishName(config_.finish)}}).c_str());
    columns_ = model_.equalizerColumns;
    rows_ = model_.equalizerRows;
    stereo_ = model_.equalizerStereo;
    interaction_ = std::make_unique<Interaction>(layout_, config_);
    return true;
}

bool CdAppliance::createGraphics(Quality quality, std::string& error) {
    if (!renderer_) {
        renderer_ = std::make_unique<SceneRenderer>(layout_, config_);
    } else {
        renderer_->destroy();
    }
    if (!renderer_->create(quality, error)) {
        return false;
    }
    renderer_->setCover(currentCover_);
    if (animator_) {
        animator_->setCoverFlip(qualitySettings(quality).details);
    }
    return true;
}

void CdAppliance::destroyGraphics() { renderer_.reset(); }

void CdAppliance::connect(std::function<void(const std::string&)> requestSwitch,
                          bool reduceMotion) {
    reduceMotion_ = reduceMotion;
    animator_ = std::make_unique<Animator>(config_, reduceMotion,
                                           qualitySettings(renderer_->quality()).details);
    cover_ = std::make_unique<cdpui::CoverArtService>([this](const std::string& bytes) {
        // Décodage sur le thread du service, envoi au GPU sur le thread graphique
        ImageData image = bytes.empty() ? ImageData() : decodeCover(bytes);
        {
            std::lock_guard<std::mutex> lock(sharedMutex_);
            coverImage_ = std::move(image);
            coverChanged_ = true;
        }
        wake_();
    });
    cdpui::UiHooks hooks;
    hooks.savePin = cdpui::saveInputPin;
    hooks.preferredBluetoothAddress = cdpui::preferredOutputDevice;
    hooks.requestCover = [this](const std::string& id, const std::string& artist,
                                const std::string& album) { cover_->request(id, artist, album); };
    hooks.clearCover = [this] { cover_->clear(); };
    hooks.log = [](const std::string& message) {
        runtime_log::errorf("[GLES] %s", message.c_str());
    };
    hooks.switchSource = std::move(requestSwitch);
    hooks.systemVolume = cdp::deviceVolume();
    controller_ = std::make_unique<cdpui::UiController>(
        engine_, model_, std::move(hooks), environmentFlag("CDPLAT_IN3D_VERBOSE"));
    // Tiroir animé : identification dès la mise sous tension, pour avoir la
    // pochette avant l'arrivée du disque. Le résultat n'est montré qu'ensuite
    if (config_.tray.enabled && !reduceMotion) {
        controller_->setDetectDelay(std::chrono::milliseconds(0));
    }
    // Le callback n'est enregistré qu'une fois l'interface prête : après un
    // échec, le moteur reste utilisable par l'interface 2D
    engine_.configureSpectrum(columns_, stereo_, rows_);
    // Le Bluetooth du moteur sert aussi au tuner et au lecteur USB (bibliothèque commune)
    cdpbt::Hub::instance().bind(&engine_);
    cdpbt::Hub::instance().setPreferredOutput(cdpui::preferredOutputDevice);
    engine_.setEventCallback([this](const PlayerEvent& event) {
        controller_->enqueueEvent(event);
        cdpbt::Hub::instance().publish(event);
        wake_();
    });
}

void CdAppliance::disconnect() {
    if (cover_) {
        cover_->stop();
    }
}

bool CdAppliance::isOn() const { return controller_ && controller_->isOn(); }

void CdAppliance::activate() { controller_->switchOn(); }

void CdAppliance::deactivate() {
    pointerCancel();
    controller_->switchOff();
}

void CdAppliance::renderBenchmarkFrame(const Camera& camera, const Viewport& viewport,
                                       double nowMs) {
    Animator animator(config_, true, false);
    ViewState view;
    for (const ButtonLayout& button : layout_.buttons) {
        view.buttons[button.name] = {false, true, false};
    }
    view.power = view.lcdEnabled = view.eqEnabled = true;
    view.lcdTop = cdpack::text("cd.afficheur.pret_haut");
    view.lcdBottom = cdpack::text("cd.afficheur.pret_bas");
    animator.update(view, "", 0);
    renderer_->render(view, animator, camera, viewport, nowMs);
}

void CdAppliance::send(const std::vector<UiInput>& inputs) {
    for (const UiInput& input : inputs) {
        // Trace des contacts (-v) : diagnostic des écrans tactiles
        runtime_log::verboseEnvf("[GLES] entree %d '%s' %d\n", static_cast<int>(input.type),
                                 input.text.c_str(), input.index);
        controller_->enqueueInput(input);
    }
}

void CdAppliance::pointerDown(Point at, const Camera& camera) {
    runtime_log::verboseEnvf("[GLES] contact en %.0f,%.0f : '%s'\n", at.x, at.y,
                             interaction_->hitTest(at, view_, camera).c_str());
    std::vector<UiInput> out;
    interaction_->pointerDown(at, view_, camera, out);
    view_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance::pointerMove(Point at, const Camera& camera) {
    std::vector<UiInput> out;
    interaction_->pointerMove(at, camera, out);
    view_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance::pointerUp(Point at, const Camera& camera) {
    std::vector<UiInput> out;
    interaction_->pointerUp(at, view_, camera, out);
    view_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance::pointerCancel() {
    std::vector<UiInput> out;
    interaction_->pointerCancel(out);
    view_.sliderHeld = interaction_->sliderHeld();
    send(out);
}

void CdAppliance::wheel(Point at, int direction, const Camera& camera) {
    std::vector<UiInput> out;
    interaction_->wheel(at, direction, view_, camera, out);
    send(out);
}

void CdAppliance::key(const std::string& name, bool ctrl, bool) {
    send({UiInput{UiInput::Type::Key, name, 0, ctrl}});
}

// Pendant la séquence, la façade n'est plus là où se trouvent ses zones tactiles
bool CdAppliance::contactsBlocked() const {
    return animator_ && animator_->sequenceRunning();
}

bool CdAppliance::update(double nowMs) {
    controller_->tick(std::chrono::steady_clock::now());
    bool dirty = false;
    nlohmann::json model = controller_->viewModel();
    if (model != lastModel_) {
        view_ = ViewState::fromJson(model);
        view_.sliderHeld = interaction_->sliderHeld();
        lastModel_ = std::move(model);
        powered_ = view_.power;
        dirty = true;
    }
    {
        std::lock_guard<std::mutex> lock(sharedMutex_);
        if (spectrumChanged_) {
            renderer_->setSpectrum(spectrum_, nowMs);
            spectrumChanged_ = false;
            dirty = dirty || view_.eqEnabled;
        }
        if (coverChanged_) {
            currentCover_ = coverImage_;
            renderer_->setCover(currentCover_);
            animator_->coverChanged(currentCover_.width > 0, nowMs);
            coverChanged_ = false;
            dirty = true;
        }
    }
    animator_->update(view_, interaction_->pressed(), nowMs);
    return dirty;
}

bool CdAppliance::animating(double nowMs) const { return animator_->active(nowMs); }

bool CdAppliance::needsFrame(double nowMs) const { return renderer_->needsFrame(view_, nowMs); }

void CdAppliance::render(const Camera& camera, const Viewport& viewport, double nowMs) {
    renderer_->render(view_, *animator_, camera, viewport, nowMs);
}

void CdAppliance::drawInScene(const StackFrame& frame, const Camera& camera, double nowMs) {
    renderer_->renderInScene(view_, *animator_, camera, frame, nowMs);
}

bool CdAppliance::ownSequence(double nowMs, float& recoil, bool& returning) const {
    if (!animator_ || !animator_->sequenceRunning()) {
        return false;
    }
    recoil = animator_->recoil(nowMs);
    returning = animator_->sequenceState() == SequenceState::Return;
    return true;
}

std::string CdAppliance::statistics() const {
    char megabytes[16];
    std::snprintf(megabytes, sizeof(megabytes), "%.1f", renderer_->gpuBytes() / (1024.0 * 1024.0));
    return cdpack::text("debug.statistiques.cd", {{"appels", std::to_string(renderer_->stats().drawCalls)},
                                                  {"sommets", std::to_string(renderer_->vertexCount())},
                                                  {"memoire", megabytes}});
}

bool CdAppliance::quitRequested() const { return controller_->quitRequested(); }

// Thread de mise à jour de l'hôte : il ne fait que relever le spectre
bool CdAppliance::background() {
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
    spectrumChanged_ = true;
    return true;
}

} // namespace cdp3d
