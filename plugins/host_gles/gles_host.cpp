// Hôte 3D natif (SDL3 + OpenGL ES 2.0) : fenêtre, caméra, bascule entre les
// appareils de la mini-chaîne. Chaque appareil dessine sa façade et traite ses
// contacts ; l'hôte ne contient aucune de leurs règles (§8.4)
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/host/appliance3d.h"
#include "plugins/common/host/source_switcher.h"
#include "plugins/player_champagne_gles/cd_appliance.h"
#if CDP_HAS_RADIO
#include "plugins/radio_gles/radio_appliance.h"
#endif
#if CDP_HAS_USB
#include "plugins/usb_gles/usb_appliance.h"
#endif

#include "gles_core/eq_overlay.h"
#include "gles_core/theme.h"
#include "gles_core/theme_overlay.h"
#include "gles_core/feet.h"
#include "gles_core/gl_window.h"
#include "gles_core/layout_fit.h"
#include "gles_core/keymap.h"
#include "gles_core/pile.h"
#include "gles_core/quality.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "plugins/common/ui_support.h"

#include "core/platform.h"
#include "core/platform_paths.h"
#include "core/plugin_interface.h"
#include "src/runtime_log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace fs = std::filesystem;

namespace {

constexpr const char* kVersion = "3.0.0";
constexpr int kStartupFrames = 60;
constexpr double kScreenshotDelayMs = 1500;
constexpr double kLogIntervalMs = 60000;
// Cadence maximale, même quand la synchronisation verticale ne bloque pas
// (fenêtre masquée, pilote sans vsync)
// Redessins continus après un changement de taille de la fenêtre (rotation sur Android)
constexpr double kResizeRedrawMs = 1500;
// Proportion à partir de laquelle un écran en paysage prend la disposition large (1080 x 480)
constexpr float kWideAspect = 2.0f;
constexpr double kMinFrameMs = 1000.0 / 62;
// La dérive du parallaxe au repos est lente : 30 images/s suffisent
constexpr double kDriftFrameMs = 1000.0 / 31;
// Code de retour de runMainThread : périphérique graphique perdu, passer en 2D
constexpr int kExitFallback = 2;

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool environmentFlag(const char* name) {
    const std::string value = environment(name);
    return !value.empty() && value != "0";
}

// Journal et sortie d'erreur : la cause d'un repli doit toujours être visible
void report(const std::string& message) {
    runtime_log::warningf("[GLES] %s", message.c_str());
    std::fprintf(stderr, "[GLES] %s\n", message.c_str());
}

double nowMs() {
    return static_cast<double>(SDL_GetTicksNS()) / 1.0e6;
}

// Code de retour : pack d'interface inutilisable (distinct des autres échecs de la 3D)
constexpr int kExitInterfacePack = 4;

class GlesInterfacePlugin : public IInterfacePlugin {
public:
    ~GlesInterfacePlugin() override { shutdown(); }

    // Pack d'interface absent, illisible, mal signé ou invalide : arrêt, sans repli sur la 2D
    // (EF-LOAD-04, EF-LOAD-06). Cette boîte est la seule chaîne d'interface écrite dans le code
    static void stopForInvalidPack(const std::vector<std::string>& errors) {
        std::string list;
        for (const std::string& line : errors) {
            list += line + "\n";
        }
        runtime_log::errorf("[GLES] interface 3D impossible :\n%s", list.c_str());
        std::fprintf(stderr, "Interface pack unusable / Pack d'interface inutilisable :\n%s", list.c_str());
        const std::string text = "Le pack d'interface est inutilisable. Réinstallez le programme.\n"
                                 "The interface pack is unusable. Please reinstall the program.\n\n" + list;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CDPlat-in3D", text.c_str(), nullptr);
        std::exit(kExitInterfacePack);
    }

    bool initialize(IPlayerEngine* engine) override {
        engine_ = engine;
        // Réglages de chaque appareil appliqués dès le démarrage
        for (const cdp::EqDevice device : {cdp::EqDevice::Cd, cdp::EqDevice::Tuner, cdp::EqDevice::Usb}) {
            cdp::syncEqualizerFromDisk(device);
        }
        sendCdEqualizer();
        if (!cdpack::sharedResources()) {
            stopForInvalidPack(cdpack::sharedErrors());
        }
        cd_ = std::make_unique<cdp3d::CdAppliance>(*engine, [this] { wake(); });
        std::string error;
        if (!cd_->load(error)) {
            report(error);
            shutdown();
            return false;
        }
        // Écran dynamique (Android, ou CDPLAT_IN3D_DYNAMIC pour l'essayer sur bureau) : le format
        // suit l'écran, sans lecteur de CD. Sinon, format du lecteur de CD : compact = pile de trois
        dynamic_ = CDP_OS_ANDROID || environmentFlag("CDPLAT_IN3D_DYNAMIC");
        disc_ = !dynamic_;
        legacyPile_ = cd_->config().format.width != cdp3d::kStandardFormat.width ||
                      cd_->config().format.height != cdp3d::kStandardFormat.height;
        useBasePlan();
        if (!createGraphics()) {
            shutdown();
            return false;
        }
        {
            int width = 0, height = 0;
            window_.pixelSize(width, height);
            applyPlanFields(planFor(width, height));
        }
        createAppliances();
        running_ = true;
        return true;
    }

    // Thread de mise à jour de l'hôte : il ne fait que relever le spectre
    void update(float) override {
        if (running_ && cd_ && cd_->background()) {
            wake();
        }
    }

    bool wantsMainThread() const override { return true; }

    int runMainThread() override {
        const int result = loop();
        running_ = false;
        return result;
    }

    void requestStop() override {
        stopRequested_ = true;
        wake();
    }

    void shutdown() override {
        running_ = false;
        switcher_.reset();
        eq_.destroy();
        theme_.destroy();
        if (cd_) {
            cd_->disconnect();
        }
#if CDP_HAS_RADIO
        if (radio_) {
            radio_->destroyGraphics();   // le contexte GL est encore courant
        }
        radio_.reset();
#endif
#if CDP_HAS_USB
        if (usb_) {
            usb_->destroyGraphics();
        }
        usb_.reset();   // enregistre la reprise et libère la sortie audio
#endif
        for (std::unique_ptr<cdp3d::FeetRenderer>& feet : feet_) {
            if (feet) {
                feet->destroy();
            }
        }
        feet_.clear();
        if (cd_) {
            cd_->destroyGraphics();
        }
        if (videoUsed_) {
            window_.destroy();
            cdp3d::GlWindow::quit();
            videoUsed_ = false;
        }
    }

    bool isRunning() const override { return running_; }
    const char* getName() const override { return "LCD 3D Interface (OpenGL ES)"; }
    const char* getVersion() const override { return kVersion; }

private:
    void createAppliances(bool firstTime = true) {
        const bool reduceMotion = environmentFlag("CDPLAT_IN3D_REDUCE_MOTION");
        // Chaque touche de bascule demande un appareil précis (EF-NAV-03)
        const auto requestSwitch = [this](const std::string& target) { switchTarget_ = target; };
        if (firstTime) {
            cd_->connect(requestSwitch, reduceMotion);
        }
        // Sans lecteur de CD (Android), le lecteur de CD n'est ni affiché ni dans la pile
        std::vector<cdphost::IAppliance*> appliances;
        all_.clear();
        if (disc_) {
            appliances.push_back(cd_.get());
            all_.push_back(cd_.get());
        }
#if CDP_HAS_RADIO
        createRadio(requestSwitch);
        if (radio_) {
            appliances.push_back(radio_.get());
            all_.push_back(radio_.get());
        }
#endif
#if CDP_HAS_USB
        createUsb(requestSwitch);
        if (usb_) {
            appliances.push_back(usb_.get());
            all_.push_back(usb_.get());
        }
#endif
        if (appliances.empty()) {   // ni tuner ni lecteur USB : le lecteur de CD reste utilisable
            appliances.push_back(cd_.get());
            all_.push_back(cd_.get());
        }
        const std::string stateDir = environment("CDPLAT_IN3D_STATE_DIR");
        switcher_ = std::make_unique<cdphost::SourceSwitcher>(
            appliances,
            (stateDir.empty() ? cdp::cacheDir() : cdp::pathFromUtf8(stateDir)) / "source.json",
            environment("CDPLAT_IN3D_SOURCE"));
        runtime_log::infof("[GLES] %s", cdpack::journalText("journal.hote.appareil_affiche", {{"id", switcher_->active().id()}}).c_str());
        if (pile_) {
            createFeet();
        }
    }

    void destroyFeet() {
        for (std::unique_ptr<cdp3d::FeetRenderer>& feet : feet_) {
            if (feet) {
                feet->destroy();
            }
        }
        feet_.clear();
    }

    // Pieds de chaque appareil de la pile (un contexte GL est courant)
    void createFeet() {
        destroyFeet();
        for (size_t i = 0; i < all_.size(); ++i) {
            auto feet = std::make_unique<cdp3d::FeetRenderer>();
            std::string error;
            if (!feet->create(applianceFormat(), cdp3d::playerDepth(applianceBody()), error)) {
                report(cdpack::journalText("journal.hote.pieds_indisponibles", {{"detail", error}}));
                feet.reset();
            }
            feet_.push_back(std::move(feet));
        }
    }

    // Format d'un appareil, et de la scène cadrée : l'appareil seul, ou la pile
    cdp3d::SceneFormat applianceFormat() const { return unit_; }
    cdp3d::SceneFormat sceneFormat() const { return scene_; }
    // Nombre d'appareils de la pile : trois sur bureau, deux sans lecteur de CD
    int pileCount() const { return disc_ ? cdp3d::kPileCount : cdp3d::kPileCount - 1; }
    // Boîtier du tuner et du lecteur USB : celui du lecteur de CD, au format de leur façade
    cdp3d::SequenceConfig applianceBody() const {
        cdp3d::SequenceConfig body = cd_->config().sequence;
        body.format = unit_;
        return dynamic_ ? cdp3d::phoneBody(body) : body;
    }

    // Disposition choisie pour l'écran : mode (pile ou appareil seul), forme de la mise en page,
    // format d'un appareil et de la scène cadrée
    struct Plan {
        bool pile{false};
        cdp3d::LayoutShape shape{cdp3d::LayoutShape::Standard};
        cdp3d::SceneFormat unit;
        cdp3d::SceneFormat scene;
        bool operator==(const Plan& other) const {
            const auto near = [](float a, float b) { return std::fabs(a - b) < 0.5f; };
            return pile == other.pile && shape == other.shape && near(unit.width, other.unit.width) &&
                   near(unit.height, other.unit.height) && near(scene.width, other.scene.width) &&
                   near(scene.height, other.scene.height);
        }
        bool operator!=(const Plan& other) const { return !(*this == other); }
    };

    static bool deviceIsTablet() {
        return SDL_IsTablet() || environmentFlag("CDPLAT_IN3D_TABLET");
    }

    // Écran dynamique (cahier Android, EF-AND-28) :
    //  - tablette en paysage : les deux appareils empilés, chacun agrandi en hauteur pour que la pile
    //    remplisse l'écran ;
    //  - sinon, un appareil à la fois (portrait ou standard), étendu à la proportion de l'écran.
    // Sans écran dynamique (bureau), le format du lecteur de CD décide, comme avant
    Plan planFor(int width, int height) const {
        Plan plan;
        if (!dynamic_) {
            plan.pile = legacyPile_;
            plan.shape = legacyPile_ ? cdp3d::LayoutShape::Compact : cdp3d::LayoutShape::Standard;
            plan.unit = cd_->config().format;
            plan.scene = legacyPile_ ? cdp3d::pileFormat(plan.unit, pileCount()) : plan.unit;
            return plan;
        }
        const float aspect = height > 0 && width > 0 ? static_cast<float>(width) / static_cast<float>(height)
                                                     : cdp3d::kStandardFormat.width / cdp3d::kStandardFormat.height;
        if (deviceIsTablet() && width > height) {
            plan.pile = true;
            plan.shape = cdp3d::LayoutShape::Compact;
            const float minimum = cdp3d::pileFormat(cdp3d::kCompactFormat, pileCount()).height;
            const float sceneHeight = std::max(minimum, cdp3d::kCompactFormat.width / aspect);
            plan.scene = {sceneHeight * aspect, sceneHeight};
            plan.unit = {plan.scene.width, cdp3d::pileApplianceHeight(sceneHeight, pileCount())};
            return plan;
        }
        // Paysage d'un téléphone allongé (au moins 2:1) : disposition large, afficheur à gauche et
        // grosses touches à droite ; en dessous, la disposition standard 16:9 étendue
        const bool portrait = height > width;
        const bool wide = !portrait && aspect >= kWideAspect;
        plan.shape = portrait ? cdp3d::LayoutShape::Portrait
                              : wide ? cdp3d::LayoutShape::Wide : cdp3d::LayoutShape::Standard;
        const cdp3d::SceneFormat base = portrait ? cdp3d::kPortraitFormat
                                        : wide   ? cdp3d::kWideFormat
                                                 : cdp3d::kStandardFormat;
        plan.unit = plan.scene = cdp3d::fitFormat(base, aspect);
        return plan;
    }

    void applyPlanFields(const Plan& plan) {
        pile_ = plan.pile;
        shape_ = plan.shape;
        unit_ = plan.unit;
        scene_ = plan.scene;
    }
    // Avant la fenêtre : format de base du lecteur de CD (bureau) ou de la forme standard
    void useBasePlan() { applyPlanFields(planFor(0, 0)); }

    cdp3d::LayoutRequest layoutRequest() const {
        cdp3d::LayoutRequest request;
        request.shape = shape_;
        request.target = dynamic_ ? unit_ : cdp3d::SceneFormat{0.0f, 0.0f};
        request.leftHanded = shape_ == cdp3d::LayoutShape::Compact && cd_->leftHanded();
        request.disc = disc_;
        return request;
    }

    // Change de disposition (rotation de l'écran, fenêtre redimensionnée) : le tuner et le lecteur
    // USB prennent la nouvelle mise en page sans s'arrêter (la station ou le morceau continue)
    void applyPlan(const Plan& plan) {
        applyPlanFields(plan);
        const cdp3d::LayoutRequest request = layoutRequest();
        std::string error;
#if CDP_HAS_RADIO
        if (radio_) {
            if (!radio_->setLayout(request, cd_->quality(), error)) {
                report(cdpack::journalText("journal.hote.tuner_indisponible", {{"detail", error}}));
            }
            radio_->setBody(applianceBody(), cd_->config().buttonShape.height);
        }
#endif
#if CDP_HAS_USB
        if (usb_) {
            if (!usb_->setLayout(request, cd_->quality(), error)) {
                report(cdpack::journalText("journal.hote.usb_indisponible", {{"detail", error}}));
            }
            usb_->setBody(applianceBody(), cd_->config().buttonShape.height);
        }
#endif
        if (pile_) {
            createFeet();
        } else {
            destroyFeet();
        }
    }

#if CDP_HAS_RADIO
    // Un tuner impossible à créer laisse le lecteur de CD utilisable
    void createRadio(const std::function<void(const std::string&)>& requestSwitch) {
        const webradio::RadioSetup setup = webradio::loadRadioSetup(
            cdp::executableDir(), environment("CDPLAT_IN3D_RADIO_FACADE"),
            environment("CDPLAT_IN3D_RADIO_FINISH"));
        auto radio = std::make_unique<radio3d::RadioAppliance>(
            setup, cdp3d::kFinishTextureFolder, requestSwitch, layoutRequest());
        radio->setBody(applianceBody(), cd_->config().buttonShape.height);
        std::string error;
        if (!radio->valid(error) || !radio->createGraphics(cd_->quality(), error)) {
            report(cdpack::journalText("journal.hote.tuner_indisponible", {{"detail", error}}));
            return;
        }
        radio_ = std::move(radio);
    }
#endif

#if CDP_HAS_USB
    // Un lecteur USB impossible à créer laisse les autres appareils utilisables
    void createUsb(const std::function<void(const std::string&)>& requestSwitch) {
        const fs::path root = cdpui::findResourceRoot(fs::path("assets") / "ressources.json");
        auto usb = std::make_unique<usb3d::UsbAppliance>(
            cd_->config().finish, cdp3d::kFinishTextureFolder, requestSwitch,
            [this] { wake(); }, std::string(), layoutRequest());
        usb->setBody(applianceBody(), cd_->config().buttonShape.height);
        usb->setReduceMotion(environmentFlag("CDPLAT_IN3D_REDUCE_MOTION"));
        std::string error;
        if (!usb->valid(error) || !usb->createGraphics(cd_->quality(), error)) {
            report(cdpack::journalText("journal.hote.usb_indisponible", {{"detail", error}}));
            return;
        }
        usb_ = std::move(usb);
    }
#endif

    // Place de chaque appareil dans la pile, de bas en haut : lecteur de CD, tuner, lecteur USB
    // Rang d'un appareil dans la pile, de bas en haut
    int stackIndex(const cdphost::IAppliance3d& appliance) const {
        const int index = appliance.id() == "radio" ? 1 : appliance.id() == "usb" ? 2 : 0;
        return disc_ ? index : std::max(0, index - 1);   // sans lecteur de CD, le tuner est en bas
    }

    float stackOffset(const cdphost::IAppliance3d& appliance) const {
        // Mode pile : les appareils sont posés sur leurs pieds, avec des marges
        if (pile_) {
            return cdp3d::pileOffset(stackIndex(appliance), applianceFormat());
        }
        // Un appareil par scène : les appareils de la bascule sont superposés, sans recouvrement
        return static_cast<float>(stackIndex(appliance)) * applianceFormat().height;
    }

    // Animation en cours : recul, retour, et hauteur du pivot dans la pile
    bool stackPose(const cdphost::IAppliance3d& shown, double now, float& recoil,
                   float& pivotY) const {
        bool returning = false;
        if (!shown.ownSequence(now, recoil, returning)) {
            if (!arrival_.running(now)) {
                return false;
            }
            recoil = arrival_.recoil(now);
            returning = arrival_.state(now) == cdp3d::StackSequence::State::Return;
        }
        // Sans second appareil, la séquence d'origine du lecteur de CD
        if (all_.size() < 2) {
            return false;
        }
        // La séquence propre d'un appareil qui reste affiché (insertion de la clé) pivote sur lui
        const float from = shown.ownSequenceInPlace() && shown.ownSequence(now, recoil, returning)
                               ? stackOffset(shown)
                               : departureY_;
        // Mode pile : la pile entière recule et tourne sur place, elle ne change pas de pivot
        if (pile_) {
            pivotY = 0;
            return true;
        }
        const float travel = cdp3d::stackTravel(returning, recoil);
        pivotY = from + (stackOffset(shown) - from) * travel;
        return true;
    }

    // Réglages de la pile : ceux du lecteur de CD, avec les angles propres de l'appareil
    cdp3d::SequenceConfig stackConfig(const cdphost::IAppliance3d& shown) const {
        cdp3d::SequenceConfig config = applianceBody();   // même épaisseur que les boîtiers
        config.format = sceneFormat();   // la pile tourne autour de son centre
        float yaw = 0, pitch = 0;
        if (shown.ownAngles(yaw, pitch)) {
            config.yawDeg = yaw;
            config.pitchDeg = pitch;
        }
        return config;
    }

    void renderStack(const cdphost::IAppliance3d& shown, const cdp3d::Camera& camera, float recoil,
                     float pivotY, double now) {
        std::vector<cdp3d::StackBox> boxes;
        for (size_t i = 0; i < all_.size(); ++i) {
            cdphost::IAppliance3d* appliance = all_[i];
            // Séquence sur place : seul l'appareil affiché est cadré ; en mode pile, la pile
            // entière reste cadrée
            const bool framed = pile_ || !(shown.ownSequenceInPlace() && appliance != &shown);
            cdp3d::FeetRenderer* feet = pile_ && i < feet_.size() ? feet_[i].get() : nullptr;
            std::vector<glm::vec3> points = appliance->boundingPoints();
            if (feet) {
                const std::vector<glm::vec3> footPoints = feet->points();
                points.insert(points.end(), footPoints.begin(), footPoints.end());
            }
            boxes.push_back({stackOffset(*appliance), std::move(points),
                             [appliance, feet, &camera, now](const cdp3d::StackFrame& frame) {
                                 appliance->drawInScene(frame, camera, now);
                                 if (feet) {
                                     feet->draw(frame);
                                 }
                             },
                             framed});
        }
        cdp3d::renderStack(stackConfig(shown), recoil, pivotY, boxes, camera, viewport(),
                           sceneFormat());
    }

    cdphost::IAppliance3d& active() {
        const std::string id = switcher_->active().id();
        for (cdphost::IAppliance3d* appliance : all_) {
            if (appliance->id() == id) {
                return *appliance;
            }
        }
        return *all_.front();
    }

    // Qualité imposée par --quality, la variable ou scene3d, sinon automatique
    bool forcedQuality(cdp3d::Quality& quality) const {
        return cdp3d::parseQuality(environment("CDPLAT_IN3D_QUALITY"), quality) ||
               cdp3d::parseQuality(cd_->config().quality, quality);
    }

    // Crée la fenêtre ; en mode pile, la réduit si elle dépasse l'écran
    bool createWindow(const cdp3d::WindowOptions& options, std::string& error) {
        if (!window_.create(options, error)) {
            return false;
        }
        if (pile_ && !dynamic_ && !options.fullscreen) {
            SDL_Rect usable{};
            if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_.window()), &usable) &&
                usable.w > 0 && usable.h > 0) {
                const cdp3d::SceneFormat scene = sceneFormat();
                const float scale =
                    std::min({1.0f, 0.95f * static_cast<float>(usable.w) / scene.width,
                              0.90f * static_cast<float>(usable.h) / scene.height});
                if (scale < 1.0f) {
                    SDL_SetWindowSize(window_.window(), static_cast<int>(scene.width * scale),
                                      static_cast<int>(scene.height * scale));
                    SDL_SetWindowPosition(window_.window(), SDL_WINDOWPOS_CENTERED,
                                          SDL_WINDOWPOS_CENTERED);
                }
            }
        }
        return true;
    }

    bool createGraphics() {
        const bool forced3d = environment("CDPLAT_IN3D_UI") == "3d";
        cdp3d::WindowOptions options;
        options.fullscreen = environmentFlag("CDPLAT_IN3D_FULLSCREEN");
        // Fenêtre à la taille de la scène (pile : 1920 x 1080) ; réduite ensuite pour tenir sur l'écran
        const cdp3d::SceneFormat scene = sceneFormat();
        options.width = static_cast<int>(scene.width);
        options.height = static_cast<int>(scene.height);
        // Essai sur bureau d'un écran dynamique : CDPLAT_IN3D_WINDOW=LARGEURxHAUTEUR (pixels)
        if (dynamic_) {
            int wantedWidth = 0, wantedHeight = 0;
            if (std::sscanf(environment("CDPLAT_IN3D_WINDOW").c_str(), "%dx%d", &wantedWidth, &wantedHeight) == 2 &&
                wantedWidth > 0 && wantedHeight > 0) {
                options.width = wantedWidth;
                options.height = wantedHeight;
            }
        }
        videoUsed_ = true;
        std::string error;
        if (!createWindow(options, error)) {
            report(error);
            return false;
        }
        const char* driver = SDL_GetCurrentVideoDriver();
        const std::string videoDriver = driver ? driver : "?";
        if (videoDriver == "kmsdrm" && !options.fullscreen) {
            options.fullscreen = true;
            if (!createWindow(options, error)) {
                report(error);
                return false;
            }
        }

        const std::string renderer = window_.glString(GL_RENDERER);
        if (cdp3d::isSoftwareRenderer(renderer) && !forced3d) {
            report(cdpack::journalText("journal.hote.rendu_logiciel", {{"rendu", renderer}}));
            return false;
        }

        cdp3d::Quality quality = cdp3d::qualityForRenderer(renderer);
        forced_ = forcedQuality(quality);
        if (quality != cdp3d::Quality::Low) {
            options.samples = 4;
            if (!createWindow(options, error)) {
                report(error);
                return false;
            }
        }
        options_ = options;

        const double started = nowMs();
        if (!cd_->createGraphics(quality, error)) {
            report(error);
            return false;
        }
        rebuildEqualizer();
        if (cd_->renderer().finishMapped()) {
            runtime_log::infof("[GLES] %s", cdpack::journalText("journal.hote.textures_chargees").c_str());
        } else {
            runtime_log::warningf("[GLES] %s", cdpack::journalText("journal.hote.textures_absentes",
                                                                   {{"detail", cd_->renderer().finishWarning()}})
                                                   .c_str());
        }
        const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_.window()));
        const char* platform = SDL_GetPlatform();
        int width = 0, height = 0;
        window_.pixelSize(width, height);
        char line[1024];
        std::snprintf(line, sizeof(line),
                      "plateforme=%s video=%s ecran=%dx%d@%.0f fenetre=%dx%d msaa=%d "
                      "GL_VENDOR=%s GL_RENDERER=%s GL_VERSION=%s qualite=%s generation=%.0f ms",
                      platform, videoDriver.c_str(), mode ? mode->w : 0, mode ? mode->h : 0,
                      mode ? mode->refresh_rate : 0.0f, width, height, window_.samples(),
                      window_.glString(GL_VENDOR).c_str(), renderer.c_str(),
                      window_.glString(GL_VERSION).c_str(), cdp3d::qualityName(quality),
                      nowMs() - started);
        runtime_log::infof("[GLES] %s", line);
        runtime_log::verboseEnvf("[GLES] %s\n", line);

        if (!forced3d && !benchmark()) {
            return false;
        }
        window_.setVsync(true);
        return true;
    }

    // 60 images de la scène au repos, sans synchronisation verticale (§3.4)
    bool benchmark() {
        window_.setVsync(false);
        const cdp3d::Camera camera(cd_->config().camera, cd_->config().format);
        std::vector<double> times;
        int width = 0, height = 0;
        window_.pixelSize(width, height);
        for (int frame = 0; frame < kStartupFrames; ++frame) {
            const double start = nowMs();
            cd_->renderBenchmarkFrame(camera, cdp3d::Viewport::fit(width, height, cd_->config().format),
                                      frame * 16.0);
            cdp3d::gl.Finish();
            times.push_back(nowMs() - start);
            window_.swap();
            SDL_PumpEvents();
            // Inutile de poursuivre une mesure déjà très mauvaise
            if (frame >= 10 && cdp3d::percentile(times, 0.5) > 4 * cdp3d::kMaxStartupMedianMs) {
                break;
            }
        }
        const double median = cdp3d::percentile(times, 0.5);
        char medianText[32];
        char p95Text[32];
        std::snprintf(medianText, sizeof(medianText), "%.1f", median);
        std::snprintf(p95Text, sizeof(p95Text), "%.1f", cdp3d::percentile(times, 0.95));
        runtime_log::infof("[GLES] %s", cdpack::journalText("journal.hote.mesure_demarrage",
                                                            {{"mediane", medianText}, {"p95", p95Text}})
                                            .c_str());
        // La mesure porte sur le niveau retenu ; un niveau trop lourd est abaissé
        if (median > cdp3d::kMaxStartupMedianMs) {
            if (!forced_ && cd_->quality() != cdp3d::Quality::Low) {
                std::string error;
                if (cd_->createGraphics(cdp3d::Quality::Low, error)) {
                    return benchmark();
                }
                report(error);
            }
            report(cdpack::journalText("journal.hote.rendu_lent", {{"mediane", std::to_string(static_cast<int>(median))}}));
            return false;
        }
        return true;
    }

    // Réveille la boucle principale ; appelable depuis tout thread
    void wake() {
        if (!wakePending_.exchange(true)) {
            SDL_Event event{};
            event.type = SDL_EVENT_USER;
            SDL_PushEvent(&event);
        }
    }

    cdp3d::Viewport viewport() const {
        int width = 0, height = 0;
        window_.pixelSize(width, height);
        return cdp3d::Viewport::fit(width, height, sceneFormat());
    }

    int loop() {
        using namespace cdp3d;
        const bool reduceMotion = environmentFlag("CDPLAT_IN3D_REDUCE_MOTION");
        const bool debugFps = environmentFlag("CDPLAT_IN3D_DEBUG_FPS");
        const std::string screenshot = environment("CDPLAT_IN3D_SCREENSHOT");
        Quality quality = cd_->quality();
        const CameraConfig& cameraConfig = cd_->config().camera;

        Camera camera(cameraConfig, sceneFormat());
        auto parallax = std::make_unique<Parallax>(cameraConfig, !reduceMotion,
                                                   quality != Quality::Low, sceneFormat());
        QualityMonitor monitor;
        cdphost::IAppliance3d* shown = &active();
        departureY_ = stackOffset(*shown);
        // Mode pile : le contact va à l'appareil désigné par sa position (EF-PILE-04), puis,
        // pendant un appui, toujours au même (capture)
        cdphost::IAppliance3d* pressed = nullptr;
        const auto frameCamera = [&](const cdphost::IAppliance3d& appliance) {
            return pile_ ? camera.forFrame(stackOffset(appliance) + applianceFormat().height)
                         : camera;
        };
        const auto targetAt = [&](Point at) -> cdphost::IAppliance3d* {
            // Une surcouche plein fenêtre (carrousel) prend tous les contacts
            if (shown->overlayOpen()) {
                return shown;
            }
            if (!pile_) {
                return shown;
            }
            const Point plane = camera.unproject(at, 0.0f);
            const int index = pileIndexAt(camera.format().height - plane.y, applianceFormat(), pileCount());
            for (cdphost::IAppliance3d* appliance : all_) {
                if (stackIndex(*appliance) == index) {
                    return appliance;
                }
            }
            return nullptr;   // pied, jeu entre appareils, marge
        };
        // Mode pile, appui sur un appareil qui n'est pas l'actif (EF-PILE-06) : seul son bouton
        // marche agit. L'actif étant en veille, il devient actif et reçoit l'appui ; sinon la
        // bascule habituelle (recul, rotation) y mène et il se met en marche à l'arrivée.
        // Renvoie true si l'appui doit être transmis à `target`
        const auto adopt = [&](cdphost::IAppliance3d* target, Point at) {
            if (!pile_ || target == shown) {
                return true;
            }
            if (target->commandAt(at, frameCamera(*target)) != "power") {
                return false;
            }
            if (switcher_->select(target->id())) {
                shown = &active();
                departureY_ = stackOffset(*shown);
                return true;
            }
            if (shown->isOn()) {
                switchTarget_ = target->id();
            }
            return false;
        };
        // La pastille des paramètres (Android) disparaît sous la surcouche plein fenêtre
        const auto badgeVisible = [&]() { return badgeShown() && !shown->overlayOpen(); };
        arrival_.configure(cd_->config().sequence);
        const bool animations = !reduceMotion && cd_->config().tray.enabled;
        bool stacked = false;
        bool dirty = true;
        bool wasAnimating = false;
        double lastFrame = -1;
        double frameStarted = -kMinFrameMs;
        long long lastScrollStep = -1;
        const double startedAt = nowMs();
        double lastLog = startedAt;
        double lastOverlay = 0;
        std::vector<double> intervals;
        std::vector<double> renderTimes;
        bool cameraPending = false;
        int idleWaitMs = 0;
        int contextLosses = 0;
        SDL_FingerID finger = 0;
        bool fingerDown = false;
        bool eqFinger = false;
        bool themeFinger = false;
        bool resized = false;
        double redrawUntil = 0;

        while (!stopRequested_) {
            // Attente bloquante entre deux images, au plus 50 ms pour les minuteries
            SDL_Event event;
            bool pending = idleWaitMs > 0 ? SDL_WaitEventTimeout(&event, idleWaitMs)
                                          : SDL_PollEvent(&event);
            while (pending) {
                const Viewport v = viewport();
                const float density = SDL_GetWindowPixelDensity(window_.window());
                const auto mouseAt = [&](float x, float y) {
                    return v.toScene(x * density, y * density);
                };
                const auto fingerAt = [&](float x, float y) {
                    return v.toScene(x * v.windowWidth, y * v.windowHeight);
                };
                switch (event.type) {
                    case SDL_EVENT_QUIT:
                    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                        stopRequested_ = true;
                        break;
                    case SDL_EVENT_USER:
                        wakePending_ = false;
                        break;
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                        resized = true;
                        // Android : la surface d'affichage est recréée à la rotation ; les images
                        // dessinées avant qu'elle soit prête sont perdues, d'où des redessins
                        // continus un instant
                        redrawUntil = nowMs() + kResizeRedrawMs;
                        dirty = true;
                        break;
                    case SDL_EVENT_WINDOW_EXPOSED:
                    case SDL_EVENT_WINDOW_RESTORED:
                        dirty = true;
                        break;
                    case SDL_EVENT_FINGER_DOWN:
                        // Pendant la séquence, la façade n'est plus là où se
                        // trouvent ses zones tactiles : les contacts sont ignorés
                        if (theme_.isOpen()) {
                            theme_.pointerDown(fingerAt(event.tfinger.x, event.tfinger.y));
                            themeFinger = true;
                            finger = event.tfinger.fingerID;
                            dirty = true;
                        } else if (!eq_.isOpen() && !fingerDown && !stacked && badgeVisible() &&
                                   cdp3d::ThemeOverlay::badgeHit(sceneFormat(), fingerAt(event.tfinger.x, event.tfinger.y))) {
                            theme_.open();
                            dirty = true;
                        } else if (eq_.isOpen()) {
                            eq_.pointerDown(fingerAt(event.tfinger.x, event.tfinger.y));
                            eqFinger = true;
                            finger = event.tfinger.fingerID;
                            dirty = true;
                        } else if (!fingerDown && !stacked) {   // premier doigt seulement
                            const Point at = fingerAt(event.tfinger.x, event.tfinger.y);
                            cdphost::IAppliance3d* target = targetAt(at);
                            if (target && !target->contactsBlocked() && adopt(target, at)) {
                                fingerDown = true;
                                finger = event.tfinger.fingerID;
                                pressed = target;
                                SDL_HideCursor();
                                parallax->touchUsed();
                                target->pointerDown(at, frameCamera(*target));
                                dirty = true;
                            }
                        }
                        break;
                    case SDL_EVENT_FINGER_MOTION:
                        if (themeFinger && event.tfinger.fingerID == finger) {
                            theme_.pointerMove(fingerAt(event.tfinger.x, event.tfinger.y));
                            dirty = true;
                        } else if (eqFinger && event.tfinger.fingerID == finger) {
                            eq_.pointerMove(fingerAt(event.tfinger.x, event.tfinger.y));
                            dirty = true;
                        } else if (fingerDown && event.tfinger.fingerID == finger && pressed) {
                            pressed->pointerMove(fingerAt(event.tfinger.x, event.tfinger.y),
                                                 frameCamera(*pressed));
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_FINGER_UP:
                    case SDL_EVENT_FINGER_CANCELED:
                        if (themeFinger && event.tfinger.fingerID == finger) {
                            if (event.type == SDL_EVENT_FINGER_UP) {
                                theme_.pointerUp(fingerAt(event.tfinger.x, event.tfinger.y));
                            } else {
                                theme_.pointerCancel();
                            }
                            themeFinger = false;
                            dirty = true;
                        } else if (eqFinger && event.tfinger.fingerID == finger) {
                            if (event.type == SDL_EVENT_FINGER_UP) {
                                eq_.pointerUp(fingerAt(event.tfinger.x, event.tfinger.y));
                            } else {
                                eq_.pointerCancel();
                            }
                            eqFinger = false;
                            dirty = true;
                        } else if (fingerDown && event.tfinger.fingerID == finger) {
                            fingerDown = false;
                            if (pressed) {
                                if (event.type == SDL_EVENT_FINGER_UP) {
                                    pressed->pointerUp(fingerAt(event.tfinger.x, event.tfinger.y),
                                                       frameCamera(*pressed));
                                } else {
                                    pressed->pointerCancel();
                                }
                            }
                            pressed = nullptr;
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                        if (event.motion.which != SDL_TOUCH_MOUSEID && theme_.isOpen()) {
                            SDL_ShowCursor();
                            theme_.pointerMove(mouseAt(event.motion.x, event.motion.y));
                            dirty = true;
                        } else if (event.motion.which != SDL_TOUCH_MOUSEID && eq_.isOpen()) {
                            SDL_ShowCursor();
                            if (eq_.pointerMove(mouseAt(event.motion.x, event.motion.y))) {
                                dirty = true;
                            }
                        } else if (event.motion.which != SDL_TOUCH_MOUSEID) {
                            SDL_ShowCursor();
                            const Point at = mouseAt(event.motion.x, event.motion.y);
                            parallax->mouseMoved(at);
                            cdphost::IAppliance3d* target = pressed ? pressed : targetAt(at);
                            if (target) {
                                target->pointerMove(at, frameCamera(*target));
                                dirty = dirty || target->pointerActive();
                            }
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_DOWN:
                        if (event.button.which != SDL_TOUCH_MOUSEID && theme_.isOpen()) {
                            if (event.button.button == SDL_BUTTON_LEFT) {
                                theme_.pointerDown(mouseAt(event.button.x, event.button.y));
                            }
                            dirty = true;
                        } else if (event.button.which != SDL_TOUCH_MOUSEID && !eq_.isOpen() && !stacked &&
                                   event.button.button == SDL_BUTTON_LEFT && badgeVisible() &&
                                   cdp3d::ThemeOverlay::badgeHit(sceneFormat(), mouseAt(event.button.x, event.button.y))) {
                            theme_.open();
                            dirty = true;
                        } else if (event.button.which != SDL_TOUCH_MOUSEID && eq_.isOpen()) {
                            if (event.button.button == SDL_BUTTON_LEFT) {
                                eq_.pointerDown(mouseAt(event.button.x, event.button.y));
                            }
                            dirty = true;
                        } else if (event.button.which != SDL_TOUCH_MOUSEID &&
                            event.button.button == SDL_BUTTON_LEFT && !stacked) {
                            const Point at = mouseAt(event.button.x, event.button.y);
                            cdphost::IAppliance3d* target = targetAt(at);
                            if (target && !target->contactsBlocked() && adopt(target, at)) {
                                pressed = target;
                                target->pointerDown(at, frameCamera(*target));
                                dirty = true;
                            }
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (event.button.which != SDL_TOUCH_MOUSEID && theme_.isOpen()) {
                            if (event.button.button == SDL_BUTTON_LEFT) {
                                theme_.pointerUp(mouseAt(event.button.x, event.button.y));
                            }
                            dirty = true;
                        } else if (event.button.which != SDL_TOUCH_MOUSEID && eq_.isOpen()) {
                            if (event.button.button == SDL_BUTTON_LEFT) {
                                eq_.pointerUp(mouseAt(event.button.x, event.button.y));
                            }
                            dirty = true;
                        } else if (event.button.which != SDL_TOUCH_MOUSEID &&
                            event.button.button == SDL_BUTTON_LEFT) {
                            const Point at = mouseAt(event.button.x, event.button.y);
                            cdphost::IAppliance3d* target = pressed ? pressed : targetAt(at);
                            if (target) {
                                target->pointerUp(at, frameCamera(*target));
                            }
                            pressed = nullptr;
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_MOUSE_WHEEL:
                        // SDL : y positif quand la molette tourne vers le haut
                        if (theme_.isOpen()) {
                            // aucune liste à faire défiler : la molette est absorbée
                        } else if (eq_.isOpen()) {
                            eq_.wheel(mouseAt(event.wheel.mouse_x, event.wheel.mouse_y),
                                      event.wheel.y > 0 ? -1 : 1);
                            dirty = true;
                        } else if (event.wheel.y != 0 && !stacked) {
                            const Point at = mouseAt(event.wheel.mouse_x, event.wheel.mouse_y);
                            cdphost::IAppliance3d* target = targetAt(at);
                            if (target && !target->contactsBlocked()) {
                                target->wheel(at, event.wheel.y > 0 ? -1 : 1, frameCamera(*target));
                            }
                        }
                        break;
                    case SDL_EVENT_WINDOW_FOCUS_LOST:
                        if (!fingerDown) {
                            for (cdphost::IAppliance3d* appliance : all_) {
                                if (appliance->pointerActive()) {
                                    appliance->pointerCancel();
                                    dirty = true;
                                }
                            }
                            pressed = nullptr;
                        }
                        break;
                    case SDL_EVENT_KEY_DOWN:
                        if (event.key.key == SDLK_AC_BACK) {
                            // Bouton Retour d'Android : ferme l'égaliseur, sinon quitte l'application
                            if (theme_.isOpen()) {
                                theme_.close();
                            } else if (eq_.isOpen()) {
                                eq_.key(cdp3d::keyName(SDLK_ESCAPE));
                            } else if (shown->handleBack()) {
                                // une fenêtre de l'appareil (recherche, liste, aide) est fermée
                            } else {
                                stopRequested_ = true;
                            }
                            dirty = true;
                        } else if (theme_.isOpen()) {
                            theme_.close();
                            dirty = true;
                        } else if (eq_.isOpen()) {
                            std::string name = cdp3d::keyName(event.key.key);
                            if (!name.empty()) {
                                eq_.key(name);
                            }
                            dirty = true;
                        } else if (!event.key.repeat) {
                            handleKey(event.key, *shown);
                        }
                        break;
                    default:
                        break;
                }
                pending = SDL_PollEvent(&event);
            }

            if (watchInterface(nowMs()) || reloadRequested_) {
                reloadRequested_ = false;
                pressed = nullptr;
                fingerDown = false;
                if (reloadInterface()) {
                    shown = &active();
                    departureY_ = stackOffset(*shown);
                    camera = Camera(cameraConfig, sceneFormat());
                    parallax = std::make_unique<Parallax>(cameraConfig, !reduceMotion,
                                                          quality != Quality::Low, sceneFormat());
                    arrival_.configure(cd_->config().sequence);
                    stacked = false;
                } else if (const auto current = cdpack::sharedResources()) {
                    refusedStamp_ = current->sourceStamp();   // pas de nouvel essai avant une autre modification
                }
                dirty = true;
            }
            // Rotation ou redimensionnement de l'écran (dynamique) : nouvelle disposition, une fois
            // la bascule d'appareil terminée
            if (dynamic_ && resized && !stacked) {
                resized = false;
                int width = 0, height = 0;
                window_.pixelSize(width, height);
                const Plan wanted = planFor(width, height);
                if (wanted != Plan{pile_, shape_, unit_, scene_}) {
                    for (cdphost::IAppliance3d* appliance : all_) {
                        appliance->pointerCancel();
                    }
                    pressed = nullptr;
                    fingerDown = false;
                    applyPlan(wanted);
                    redrawUntil = nowMs() + kResizeRedrawMs;
                    runtime_log::infof("[GLES] %s",
                                       cdpack::journalText(pile_ ? "journal.hote.format_pile"
                                                           : shape_ == cdp3d::LayoutShape::Portrait
                                                               ? "journal.hote.format_portrait"
                                                           : shape_ == cdp3d::LayoutShape::Wide
                                                               ? "journal.hote.format_large"
                                                               : "journal.hote.format_paysage")
                                           .c_str());
                    departureY_ = stackOffset(*shown);
                    camera = Camera(cameraConfig, sceneFormat());
                    parallax = std::make_unique<Parallax>(cameraConfig, !reduceMotion,
                                                          quality != Quality::Low, sceneFormat());
                    dirty = true;
                }
            }
            const double now = nowMs();
            if (now < redrawUntil) {
                dirty = true;
            }
            sendCdEqualizer();
            if (eq_.update(now)) {
                dirty = true;
            }
            // Les deux logiques avancent ; seul l'appareil affiché est dessiné
            for (cdphost::IAppliance3d* appliance : all_) {
                // Mode pile : les trois appareils sont à l'écran
                if (appliance->update(now) && (pile_ || appliance == shown)) {
                    dirty = true;
                }
            }
            if (shown->quitRequested()) {
                break;
            }
            if (!switchTarget_.empty()) {
                const std::string target = std::move(switchTarget_);
                switchTarget_.clear();
                for (cdphost::IAppliance3d* appliance : all_) {
                    appliance->pointerCancel();
                }
                pressed = nullptr;
                const float from = stackOffset(*shown);
                if (target == "eq") {
                    // Touche EQ : la fenêtre de l'égaliseur, aux couleurs de l'appareil affiché
                    const std::array<float, 3> ink = shown->eqInk();
                    const std::string id = shown->id();
                    eq_.open({ink[0], ink[1], ink[2]}, id == "radio" ? cdp::EqDevice::Tuner
                                                      : id == "usb" ? cdp::EqDevice::Usb
                                                                    : cdp::EqDevice::Cd);
                    dirty = true;
                } else if (!stacked && !pile_ && !shown->isOn() && !switcher_->switching()) {
                    // Mode 4/3, appareil affiché éteint : les boutons CD, USB et TUNER restent
                    // actifs. L'appareil choisi est affiché, mis sous tension sans lecture
                    if (target != shown->id() && switcher_->select(target)) {
                        shown = &active();
                        departureY_ = stackOffset(*shown);
                    }
                    if (target == shown->id() && !shown->isOn()) {
                        shown->activateIdle();
                    }
                    shown->update(now);
                    fingerDown = false;
                    dirty = true;
                } else if (!stacked && switcher_->requestSwitch(target)) {
                    shown = &active();
                    departureY_ = from;
                    if (animations && !shown->startsBeforeAnimation()) {
                        arrival_.start(now);
                    }
                    shown->update(now);
                    fingerDown = false;
                    dirty = true;
                }
            }
            float recoil = 0;
            float pivotY = 0;
            const bool wasStacked = stacked;
            stacked = stackPose(*shown, now, recoil, pivotY);
            if (!stacked) {
                // Animation terminée, ou aucune : l'appareil choisi démarre
                if (switcher_->switching()) {
                    switcher_->finishSwitch();
                    shown->update(now);
                    dirty = true;
                }
                // La prochaine mise sous tension part de l'appareil affiché
                departureY_ = stackOffset(*shown);
                arrival_.stop();
            }
            dirty = dirty || stacked != wasStacked;
            parallax->setPressed(pressed ? pressed->pointerActive() : shown->pointerActive());
            const bool cameraMoved = parallax->update(now);
            if (cameraMoved) {
                camera.setAngles(parallax->yawDeg(), parallax->pitchDeg());
            }

            bool animating = stacked || shown->animating(now);
            // Le défilement avance par pas de 1/60 s
            bool scrolling = shown->needsFrame(now);
            if (pile_) {
                for (cdphost::IAppliance3d* appliance : all_) {
                    animating = animating || appliance->animating(now);
                    scrolling = scrolling || appliance->needsFrame(now);
                }
            }
            const long long scrollStep = static_cast<long long>(now / (1000.0 / 60));
            const bool scrollDue = scrolling && scrollStep != lastScrollStep;
            if (debugFps && now - lastOverlay >= 500) {
                lastOverlay = now;
                shown->setOverlay(statistics(*shown, intervals, renderTimes));
                dirty = true;
            }
            // Une dernière image après la fin d'une animation montre l'état final
            const bool urgent = dirty || animating || wasAnimating || scrollDue;
            const double sinceFrame = now - frameStarted;
            cameraPending = cameraPending || cameraMoved;
            const bool due = urgent ? sinceFrame >= kMinFrameMs
                                    : cameraPending && sinceFrame >= kDriftFrameMs;
            if (!due) {
                // Rien à dessiner, ou trop tôt : l'échéance suivante est attendue
                if (urgent || cameraPending || scrolling) {
                    const double wait =
                        urgent ? kMinFrameMs - sinceFrame
                        : cameraPending ? kDriftFrameMs - sinceFrame : 3.0;
                    // Interrompue par tout événement : l'appui reste immédiat
                    idleWaitMs = static_cast<int>(std::clamp(wait, 1.0, 16.0));
                } else {
                    monitor.reset();
                    lastFrame = -1;
                    idleWaitMs = 50;
                }
            } else {
                idleWaitMs = 0;
                // Seuls les rendus à pleine cadence renseignent sur la fluidité
                if (!urgent) {
                    monitor.reset();
                    lastFrame = -1;
                }
                cameraPending = false;
                frameStarted = now;
                wasAnimating = animating;
                lastScrollStep = scrollStep;
                const double start = nowMs();
                if (stacked || pile_) {
                    renderStack(*shown, camera, recoil, pivotY, now);
                } else {
                    shown->render(camera, viewport(), now);
                }
                shown->drawOverlay(viewport(), now);
                if (eq_.isOpen()) {
                    eq_.render(viewport(), sceneFormat());
                }
                if (theme_.isOpen()) {
                    theme_.render(viewport(), sceneFormat());
                } else if (badgeVisible() && !stacked && !eq_.isOpen()) {
                    theme_.renderBadge(viewport(), sceneFormat());
                }
                renderTimes.push_back(nowMs() - start);

                if (!screenshot.empty() && now - startedAt >= kScreenshotDelayMs) {
                    saveScreenshot(screenshot);
                    break;
                }
                const GLenum glError = gl.GetError();
                window_.swap();
                dirty = !screenshot.empty();

                // EGL_CONTEXT_LOST (ANGLE, veille) : tout est reconstruit par le code
                if (glError == 0x0507) {
                    if (++contextLosses > 1 || !rebuild(quality)) {
                        report(cdpack::journalText("journal.hote.contexte_perdu"));
                        return kExitFallback;
                    }
                    dirty = true;
                } else if (glError != GL_NO_ERROR) {
#ifndef NDEBUG
                    char code[16];
                    std::snprintf(code, sizeof(code), "0x%04x", glError);
                    runtime_log::errorf("[GLES] %s", cdpack::journalText("journal.hote.erreur_opengl", {{"code", code}}).c_str());
#endif
                }

                const double after = nowMs();
                if (lastFrame >= 0) {
                    const double interval = after - lastFrame;
                    intervals.push_back(interval);
                    if (!forced_ && quality != Quality::Low && monitor.addFrame(after, interval)) {
                        quality = static_cast<Quality>(static_cast<int>(quality) - 1);
                        runtime_log::warningf("[GLES] %s", cdpack::journalText("journal.hote.qualite_abaissee",
                                                                               {{"niveau", qualityName(quality)}})
                                                               .c_str());
                        if (!rebuild(quality)) {
                            return kExitFallback;
                        }
                        parallax = std::make_unique<Parallax>(cameraConfig, !reduceMotion,
                                                              quality != Quality::Low,
                                                              sceneFormat());
                        camera.setAngles(0, 0);
                        dirty = true;
                    }
                }
                lastFrame = after;
            }

            if (now - lastLog >= kLogIntervalMs) {
                lastLog = now;
                runtime_log::infof("[GLES] %s", statistics(*shown, intervals, renderTimes).c_str());
                intervals.clear();
                renderTimes.clear();
            }
            // Fenêtre glissante des mesures
            for (std::vector<double>* series : {&intervals, &renderTimes}) {
                if (series->size() > 3600) {
                    series->erase(series->begin(), series->begin() + 600);
                }
            }
        }
        return 0;
    }

    // Surveille le dossier source : une modification stable pendant 300 ms déclenche le rechargement
    // (EF-LOAD-07). Sans effet quand l'interface vient d'un pack
    bool watchInterface(double now) {
        if (now < nextWatch_) {
            return false;
        }
        nextWatch_ = now + 250;
        const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
        if (!resources || !resources->isSource()) {
            return false;
        }
        const std::string stamp = resources->sourceStamp();
        if (stamp == resources->loadedStamp() || stamp == refusedStamp_) {
            pendingStamp_.clear();
            return false;
        }
        if (stamp != pendingStamp_) {
            pendingStamp_ = stamp;   // encore en train de changer
            pendingSince_ = now;
            return false;
        }
        if (now - pendingSince_ < 300) {
            return false;
        }
        pendingStamp_.clear();
        return true;
    }

    // Relit l'interface et reconstruit les appareils. Une source invalide est refusée : l'interface
    // en cours reste affichée et l'erreur est journalisée. Le lecteur de CD garde son état ; le tuner
    // et le lecteur USB sont recréés (lecture arrêtée, reprise enregistrée)
    bool reloadInterface() {
        const std::shared_ptr<cdpack::UiResources> previous = cdpack::sharedResources();
        std::vector<std::string> errors;
        if (!cdpack::reloadSharedResources(errors)) {
            for (const std::string& line : errors) {
                report(cdpack::journalText("journal.hote.rechargement_refuse", {{"detail", line}}));
            }
            return false;
        }
        std::string error;
        if (!applyInterface(error)) {
            report(cdpack::journalText("journal.hote.rechargement_refuse", {{"detail", error}}));
            cdpack::setSharedResources(previous);   // retour à l'interface qui marchait
            std::string again;
            if (!applyInterface(again)) {
                report(again);
            }
            return false;
        }
        runtime_log::infof("[GLES] %s",
                           cdpack::journalText("journal.hote.interface_rechargee",
                                               {{"generation", std::to_string(cdpack::sharedResources()->generation())}})
                               .c_str());
        return true;
    }

    bool applyInterface(std::string& error) {
        cdp3d::reloadThemes();   // liste du pack relue, choix mémorisé conservé
        const cdp3d::Quality quality = cd_->quality();
        switcher_.reset();
#if CDP_HAS_RADIO
        if (radio_) {
            radio_->destroyGraphics();
        }
        radio_.reset();
#endif
#if CDP_HAS_USB
        if (usb_) {
            usb_->destroyGraphics();
        }
        usb_.reset();
#endif
        for (std::unique_ptr<cdp3d::FeetRenderer>& feet : feet_) {
            if (feet) {
                feet->destroy();
            }
        }
        feet_.clear();
        cd_->destroyGraphics();
        if (!cd_->load(error) || !cd_->createGraphics(quality, error)) {
            return false;
        }
        createAppliances(false);
        rebuildEqualizer();
        return true;
    }

    void handleKey(const SDL_KeyboardEvent& key, cdphost::IAppliance3d& target) {
        const bool ctrl = (key.mod & SDL_KMOD_CTRL) != 0;
        const bool shift = (key.mod & SDL_KMOD_SHIFT) != 0;
        // Code de touche déjà traduit selon la disposition du clavier (AZERTY...)
        std::string name = cdp3d::keyName(key.key);
        // Rangée des chiffres : sur AZERTY, elle donne des signes sans Maj
        if (key.scancode >= SDL_SCANCODE_1 && key.scancode <= SDL_SCANCODE_9) {
            name = std::string(1, static_cast<char>('1' + (key.scancode - SDL_SCANCODE_1)));
        }
        if (name.empty()) {
            return;
        }
        // Ctrl+R : relire l'interface (dossier source ou pack) sans quitter (EF-LOAD-07)
        if (ctrl && (name == "r" || name == "R")) {
            reloadRequested_ = true;
            wake();
            return;
        }
        // Ctrl+T : écran Paramètres (thèmes), comme la pastille d'Android
        if (ctrl && (name == "t" || name == "T")) {
            if (!eq_.isOpen()) {
                theme_.open();
                wake();
            }
            return;
        }
        if (!ctrl && (name == "f" || name == "F")) {
            const bool full = (SDL_GetWindowFlags(window_.window()) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(window_.window(), !full);
            return;
        }
        target.key(name, ctrl, shift);
    }

    bool rebuild(cdp3d::Quality quality) {
        for (cdphost::IAppliance3d* appliance : all_) {
            std::string error;
            appliance->destroyGraphics();
            if (!appliance->createGraphics(quality, error)) {
                report(error);
                return false;
            }
        }
        rebuildEqualizer();
        return true;
    }

    // Transmet au moteur les réglages du lecteur de CD quand ils changent
    void sendCdEqualizer() {
        const cdp::EqualizerSettings& settings = cdp::equalizerSettings(cdp::EqDevice::Cd);
        const unsigned version = settings.version();
        if (version != cdEqualizerSent_) {
            const cdp::EqGains gains = settings.gains();
            engine_->setEqualizer(gains.data(), cdp::kEqBands, settings.enabled());
            cdEqualizerSent_ = version;
        }
    }

    // Pastille « Paramètres » : sous Android, où aucun clavier n'ouvre l'écran des thèmes
    bool badgeShown() const { return CDP_OS_ANDROID && !pile_; }

    // Fenêtre de l'égaliseur : à recréer avec le contexte graphique
    void rebuildEqualizer() {
        std::string error;
        eq_.destroy();
        if (!eq_.create(error)) {
            report(error);
        }
        // Écran Paramètres : mêmes ressources graphiques, recréées avec le contexte ; reste ouvert
        // si un changement de thème a provoqué la reconstruction
        const bool wasOpen = theme_.isOpen();
        theme_.destroy();
        error.clear();
        if (!theme_.create(error)) {
            report(error);
        } else if (wasOpen) {
            theme_.open();
        }
        theme_.onSelect = [this](const std::string& id) { chooseTheme(id); };
    }

    // Thème touché dans les Paramètres : mémorisé puis appliqué par la relecture de l'interface
    // (libère les textures de l'ancienne finition, recrée les appareils et leurs textures)
    void chooseTheme(const std::string& id) {
        if (id == cdp3d::activeTheme().id && cdp3d::themeChosen()) {
            return;
        }
        std::string error;
        if (!cdp3d::setActiveTheme(id, error) && !error.empty()) {
            report(cdpack::journalText("journal.hote.theme_refuse", {{"detail", error}}));
            return;
        }
        if (!error.empty()) {
            report(error);   // thème appliqué, mais non mémorisé
        }
        reloadRequested_ = true;
        wake();
    }

    std::string statistics(const cdphost::IAppliance3d& appliance,
                           const std::vector<double>& intervals,
                           const std::vector<double>& renderTimes) const {
        const double median = cdp3d::percentile(intervals, 0.5);
        char line[384];
        std::snprintf(line, sizeof(line),
                      "%.0f img/s  med %.1f ms  p95 %.1f ms  cpu %.1f ms  %s  %s",
                      median > 0 ? 1000.0 / median : 0.0, median,
                      cdp3d::percentile(intervals, 0.95), cdp3d::percentile(renderTimes, 0.5),
                      appliance.statistics().c_str(), cdp3d::qualityName(cd_->quality()));
        return line;
    }

    void saveScreenshot(const std::string& path) {
        const cdp3d::ImageData image = window_.readPixels();
        const fs::path target = cdp::pathFromUtf8(path);
        std::vector<unsigned char> png;
        stbi_write_png_to_func(
            [](void* context, void* data, int size) {
                auto* out = static_cast<std::vector<unsigned char>*>(context);
                const auto* bytes = static_cast<unsigned char*>(data);
                out->insert(out->end(), bytes, bytes + size);
            },
            &png, image.width, image.height, 4, image.rgba.data(), image.width * 4);
#if CDP_OS_WINDOWS
        FILE* file = _wfopen(target.c_str(), L"wb");
#else
        FILE* file = std::fopen(target.c_str(), "wb");
#endif
        if (!file) {
            report(cdpack::journalText("journal.hote.capture_impossible", {{"chemin", path}}));
            return;
        }
        std::fwrite(png.data(), 1, png.size(), file);
        std::fclose(file);
    }

    IPlayerEngine* engine_{nullptr};
    cdp3d::GlWindow window_;
    cdp3d::WindowOptions options_;
    bool videoUsed_{false};
    bool forced_{false};
    bool pile_{false};   // trois appareils compacts empilés
    bool dynamic_{false};      // le format suit l'écran (Android)
    bool disc_{true};          // faux : pas de lecteur de CD dans la liste des appareils (Android)
    bool legacyPile_{false};   // bureau : le format du lecteur de CD est compact
    cdp3d::LayoutShape shape_{cdp3d::LayoutShape::Standard};
    cdp3d::SceneFormat unit_{cdp3d::kStandardFormat};    // format d'un appareil
    cdp3d::SceneFormat scene_{cdp3d::kStandardFormat};   // scène cadrée : l'appareil ou la pile
    std::vector<std::unique_ptr<cdp3d::FeetRenderer>> feet_;
    std::unique_ptr<cdp3d::CdAppliance> cd_;
#if CDP_HAS_RADIO
    std::unique_ptr<radio3d::RadioAppliance> radio_;
#endif
#if CDP_HAS_USB
    std::unique_ptr<usb3d::UsbAppliance> usb_;
#endif
    std::vector<cdphost::IAppliance3d*> all_;
    std::unique_ptr<cdphost::SourceSwitcher> switcher_;
    cdp3d::StackSequence arrival_;
    float departureY_{0};
    std::string switchTarget_;
    cdp3d::EqOverlay eq_;
    unsigned cdEqualizerSent_{0};
    cdp3d::ThemeOverlay theme_;   // écran Paramètres : thèmes (Android : pastille du coin)

    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> reloadRequested_{false};
    double nextWatch_{0};
    double pendingSince_{0};
    std::string pendingStamp_;
    std::string refusedStamp_;
    std::atomic<bool> wakePending_{false};
};

} // namespace

DECLARE_PLUGIN(GlesInterfacePlugin)
