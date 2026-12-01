// Plugin d'interface 3D natif (SDL3 + OpenGL ES 2.0)
#include "gles_core/finish.h"
#include "core/animator.h"
#include "core/interaction.h"
#include "gles_core/keymap.h"
#include "gles_core/quality.h"
#include "gles_core/gl_window.h"
#include "render/scene.h"

#include "../common/cover_art_service.h"
#include "../common/ui_support.h"
#include "../player_champagne_web/layout_model.h"
#include "../player_champagne_web/ui_controller.h"

#include "../../core/platform.h"
#include "../../core/platform_paths.h"
#include "../../core/plugin_interface.h"
#include "../../src/runtime_log.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include <stb_image.h>
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image_resize2.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace fs = std::filesystem;
using cdpui::UiInput;

namespace {

constexpr const char* kVersion = "3.0.0";
constexpr auto kSpectrumInterval = std::chrono::milliseconds(50);
constexpr int kStartupFrames = 60;
constexpr double kScreenshotDelayMs = 1500;
constexpr double kLogIntervalMs = 60000;
// Cadence maximale, même quand la synchronisation verticale ne bloque pas
// (fenêtre masquée, pilote sans vsync)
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

// Pochette décodée et recadrée dans un carré de 512, proportions conservées
cdp3d::ImageData decodeCover(const std::string& bytes) {
    cdp3d::ImageData result;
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

class GlesInterfacePlugin : public IInterfacePlugin {
public:
    ~GlesInterfacePlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        engine_ = engine;
        if (!loadResources() || !createGraphics()) {
            shutdown();
            return false;
        }
        createController();
        // Le callback n'est enregistré qu'une fois l'initialisation réussie :
        // après un échec, le moteur reste utilisable par l'interface 2D
        engine_->configureSpectrum(columns_, stereo_, rows_);
        engine_->setEventCallback([this](const PlayerEvent& event) {
            controller_->enqueueEvent(event);
            wake();
        });
        running_ = true;
        return true;
    }

    // Thread de mise à jour de l'hôte : il ne fait que relever le spectre
    void update(float) override {
        if (!running_ || !powered_) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        if (now - lastSpectrum_ < kSpectrumInterval) {
            return;
        }
        lastSpectrum_ = now;
        std::vector<int> levels = engine_->getSpectrumLevels();
        {
            std::lock_guard<std::mutex> lock(sharedMutex_);
            if (levels == spectrum_) {
                return;
            }
            spectrum_ = std::move(levels);
            spectrumChanged_ = true;
        }
        wake();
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
        if (cover_) {
            cover_->stop();
        }
        renderer_.reset();      // le contexte GL est encore courant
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
    bool loadResources() {
        const fs::path marker = fs::path("assets") / "ressources.json";
        const fs::path root = cdpui::findResourceRoot(marker);
        if (root.empty()) {
            report("assets/ressources.json introuvable (--webroot <dossier>)");
            return false;
        }
        const std::string text = cdpui::readTextFile(root / marker);
        std::string error;
        if (!cdpui::LayoutModel::parse(text, model_)) {
            report("assets/ressources.json invalide");
            return false;
        }
        if (!cdp3d::parseSceneResources(text, layout_, config_, error)) {
            report("section scene3d invalide : " + error);
            return false;
        }
        config_.finish = cdp3d::resolveFinish(
            environment("CDPLAT_IN3D_FINISH"),
            cdp3d::installedFinishFile(cdp::executableDir()));
        config_.textureDir = cdp::pathToUtf8(root / "assets" / "textures");
        runtime_log::infof("[GLES] finition : %s", cdp3d::finishName(config_.finish));
        columns_ = model_.equalizerColumns;
        rows_ = model_.equalizerRows;
        stereo_ = model_.equalizerStereo;
        return true;
    }

    // Qualité imposée par --quality, la variable ou scene3d, sinon automatique
    bool forcedQuality(cdp3d::Quality& quality) const {
        return cdp3d::parseQuality(environment("CDPLAT_IN3D_QUALITY"), quality) ||
               cdp3d::parseQuality(config_.quality, quality);
    }

    bool createGraphics() {
        const bool forced3d = environment("CDPLAT_IN3D_UI") == "3d";
        cdp3d::WindowOptions options;
        options.fullscreen = environmentFlag("CDPLAT_IN3D_FULLSCREEN");
        videoUsed_ = true;
        std::string error;
        if (!window_.create(options, error)) {
            report(error);
            return false;
        }
        const char* driver = SDL_GetCurrentVideoDriver();
        const std::string videoDriver = driver ? driver : "?";
        if (videoDriver == "kmsdrm" && !options.fullscreen) {
            options.fullscreen = true;
            if (!window_.create(options, error)) {
                report(error);
                return false;
            }
        }

        const std::string renderer = window_.glString(GL_RENDERER);
        if (cdp3d::isSoftwareRenderer(renderer) && !forced3d) {
            report("rendu logiciel (" + renderer + ") : interface 3D abandonnée");
            return false;
        }

        cdp3d::Quality quality = cdp3d::qualityForRenderer(renderer);
        forced_ = forcedQuality(quality);
        if (quality != cdp3d::Quality::Low) {
            options.samples = 4;
            if (!window_.create(options, error)) {
                report(error);
                return false;
            }
        }
        options_ = options;

        const double started = nowMs();
        renderer_ = std::make_unique<cdp3d::SceneRenderer>(layout_, config_);
        if (!renderer_->create(quality, error)) {
            report(error);
            return false;
        }
        if (renderer_->finishMapped()) {
            runtime_log::infof("[GLES] textures de finition chargees");
        } else {
            runtime_log::warningf("[GLES] textures de finition absentes, metal genere : %s",
                                  renderer_->finishWarning().c_str());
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
        const cdp3d::Camera camera(config_.camera);
        cdp3d::Animator animator(config_, true, false);
        cdp3d::ViewState view;
        for (const cdp3d::ButtonLayout& button : layout_.buttons) {
            view.buttons[button.name] = {false, true, false};
        }
        view.power = view.lcdEnabled = view.eqEnabled = true;
        view.lcdTop = "CD PLAYER";
        view.lcdBottom = "READY";
        animator.update(view, "", 0);
        std::vector<double> times;
        int width = 0, height = 0;
        window_.pixelSize(width, height);
        for (int frame = 0; frame < kStartupFrames; ++frame) {
            const double start = nowMs();
            renderer_->render(view, animator, camera, cdp3d::Viewport::fit(width, height),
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
        runtime_log::infof("[GLES] mesure de demarrage : mediane %.1f ms, p95 %.1f ms", median,
                           cdp3d::percentile(times, 0.95));
        // La mesure porte sur le niveau retenu ; un niveau trop lourd est abaissé
        if (median > cdp3d::kMaxStartupMedianMs) {
            if (!forced_ && renderer_->quality() != cdp3d::Quality::Low) {
                std::string error;
                if (renderer_->create(cdp3d::Quality::Low, error)) {
                    return benchmark();
                }
                report(error);
            }
            report("rendu trop lent (" + std::to_string(static_cast<int>(median)) +
                   " ms par image) : interface 3D abandonnée");
            return false;
        }
        return true;
    }

    void createController() {
        cover_ = std::make_unique<cdpui::CoverArtService>([this](const std::string& bytes) {
            // Décodage sur le thread du service, envoi au GPU sur le thread graphique
            cdp3d::ImageData image = bytes.empty() ? cdp3d::ImageData() : decodeCover(bytes);
            {
                std::lock_guard<std::mutex> lock(sharedMutex_);
                coverImage_ = std::move(image);
                coverChanged_ = true;
            }
            wake();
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
        controller_ = std::make_unique<cdpui::UiController>(
            *engine_, model_, std::move(hooks), environmentFlag("CDPLAT_IN3D_VERBOSE"));
        // Tiroir animé : identification dès la mise sous tension, pour avoir la
        // pochette avant l'arrivée du disque. Le résultat n'est montré qu'ensuite
        if (config_.tray.enabled && !environmentFlag("CDPLAT_IN3D_REDUCE_MOTION")) {
            controller_->setDetectDelay(std::chrono::milliseconds(0));
        }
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
        return cdp3d::Viewport::fit(width, height);
    }

    int loop() {
        using namespace cdp3d;
        const bool reduceMotion = environmentFlag("CDPLAT_IN3D_REDUCE_MOTION");
        const bool debugFps = environmentFlag("CDPLAT_IN3D_DEBUG_FPS");
        const std::string screenshot = environment("CDPLAT_IN3D_SCREENSHOT");
        Quality quality = renderer_->quality();

        Camera camera(config_.camera);
        Animator animator(config_, reduceMotion, quality != Quality::Low);
        Interaction interaction(layout_, config_);
        auto parallax = std::make_unique<Parallax>(config_.camera, !reduceMotion,
                                                   quality != Quality::Low);
        QualityMonitor monitor;
        ViewState view;
        nlohmann::json lastModel;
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

        while (!stopRequested_) {
            // Attente bloquante entre deux images, au plus 50 ms pour les minuteries
            SDL_Event event;
            bool pending = idleWaitMs > 0 ? SDL_WaitEventTimeout(&event, idleWaitMs)
                                          : SDL_PollEvent(&event);
            std::vector<UiInput> inputs;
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
                    case SDL_EVENT_WINDOW_EXPOSED:
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                    case SDL_EVENT_WINDOW_RESTORED:
                        dirty = true;
                        break;
                    case SDL_EVENT_FINGER_DOWN:
                        // Pendant la séquence, la façade n'est plus là où se
                        // trouvent ses zones tactiles : les contacts sont ignorés
                        if (!fingerDown && !animator.sequenceRunning()) {   // premier doigt seulement
                            fingerDown = true;
                            finger = event.tfinger.fingerID;
                            SDL_HideCursor();
                            parallax->touchUsed();
                            interaction.pointerDown(fingerAt(event.tfinger.x, event.tfinger.y),
                                                    view, camera, inputs);
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_FINGER_MOTION:
                        if (fingerDown && event.tfinger.fingerID == finger) {
                            interaction.pointerMove(fingerAt(event.tfinger.x, event.tfinger.y),
                                                    camera, inputs);
                        }
                        break;
                    case SDL_EVENT_FINGER_UP:
                    case SDL_EVENT_FINGER_CANCELED:
                        if (fingerDown && event.tfinger.fingerID == finger) {
                            fingerDown = false;
                            if (event.type == SDL_EVENT_FINGER_UP) {
                                interaction.pointerUp(fingerAt(event.tfinger.x, event.tfinger.y),
                                                      view, camera, inputs);
                            } else {
                                interaction.pointerCancel(inputs);
                            }
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                        if (event.motion.which != SDL_TOUCH_MOUSEID) {
                            SDL_ShowCursor();
                            const Point at = mouseAt(event.motion.x, event.motion.y);
                            parallax->mouseMoved(at);
                            interaction.pointerMove(at, camera, inputs);
                        }
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                        const Point at = mouseAt(event.button.x, event.button.y);
                        runtime_log::verboseEnvf("[GLES] souris bouton %d en %.0f,%.0f : '%s'\n",
                                                 event.button.button, at.x, at.y,
                                                 interaction.hitTest(at, view, camera).c_str());
                        if (event.button.which != SDL_TOUCH_MOUSEID &&
                            event.button.button == SDL_BUTTON_LEFT &&
                            !animator.sequenceRunning()) {
                            interaction.pointerDown(mouseAt(event.button.x, event.button.y), view,
                                                    camera, inputs);
                            dirty = true;
                        }
                        break;
                    }
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (event.button.which != SDL_TOUCH_MOUSEID &&
                            event.button.button == SDL_BUTTON_LEFT) {
                            interaction.pointerUp(mouseAt(event.button.x, event.button.y), view,
                                                  camera, inputs);
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_MOUSE_WHEEL:
                        // SDL : y positif quand la molette tourne vers le haut
                        if (event.wheel.y != 0 && !animator.sequenceRunning()) {
                            interaction.wheel(mouseAt(event.wheel.mouse_x, event.wheel.mouse_y),
                                              event.wheel.y > 0 ? -1 : 1, view, camera, inputs);
                        }
                        break;
                    case SDL_EVENT_WINDOW_FOCUS_LOST:
                        if (interaction.pointerActive() && !fingerDown) {
                            interaction.pointerCancel(inputs);
                            dirty = true;
                        }
                        break;
                    case SDL_EVENT_KEY_DOWN:
                        if (!event.key.repeat) {
                            handleKey(event.key, inputs);
                        }
                        break;
                    default:
                        break;
                }
                pending = SDL_PollEvent(&event);
            }

            for (const UiInput& input : inputs) {
                // Trace des contacts (-v) : diagnostic des écrans tactiles
                runtime_log::verboseEnvf("[GLES] entree %d '%s' %d\n",
                                         static_cast<int>(input.type), input.text.c_str(),
                                         input.index);
                controller_->enqueueInput(input);
            }
            const double now = nowMs();
            controller_->tick(std::chrono::steady_clock::now());
            if (controller_->quitRequested()) {
                break;
            }
            nlohmann::json model = controller_->viewModel();
            if (model != lastModel) {
                view = ViewState::fromJson(model);
                lastModel = std::move(model);
                powered_ = view.power;
                dirty = true;
            }
            {
                std::lock_guard<std::mutex> lock(sharedMutex_);
                if (spectrumChanged_) {
                    renderer_->setSpectrum(spectrum_, now);
                    spectrumChanged_ = false;
                    dirty = dirty || view.eqEnabled;
                }
                if (coverChanged_) {
                    currentCover_ = coverImage_;
                    renderer_->setCover(currentCover_);
                    animator.coverChanged(currentCover_.width > 0, now);
                    coverChanged_ = false;
                    dirty = true;
                }
            }
            animator.update(view, interaction.pressed(), now);
            parallax->setPressed(interaction.pointerActive());
            const bool cameraMoved = parallax->update(now);
            if (cameraMoved) {
                camera.setAngles(parallax->yawDeg(), parallax->pitchDeg());
            }

            const bool animating = animator.active(now);
            // Le défilement avance par pas de 1/60 s
            const bool scrolling = renderer_->needsFrame(view, now);
            const long long scrollStep = static_cast<long long>(now / (1000.0 / 60));
            const bool scrollDue = scrolling && scrollStep != lastScrollStep;
            if (debugFps && now - lastOverlay >= 500) {
                lastOverlay = now;
                renderer_->setOverlay(statistics(intervals, renderTimes));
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
                renderer_->render(view, animator, camera, viewport(), now);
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
                        report("contexte graphique perdu : passage à l'interface 2D");
                        return kExitFallback;
                    }
                    dirty = true;
                } else if (glError != GL_NO_ERROR) {
#ifndef NDEBUG
                    runtime_log::errorf("[GLES] erreur OpenGL 0x%04x", glError);
#endif
                }

                const double after = nowMs();
                if (lastFrame >= 0) {
                    const double interval = after - lastFrame;
                    intervals.push_back(interval);
                    if (!forced_ && quality != Quality::Low && monitor.addFrame(after, interval)) {
                        quality = static_cast<Quality>(static_cast<int>(quality) - 1);
                        runtime_log::warningf("[GLES] images trop lentes : qualite abaissee (%s)",
                                              qualityName(quality));
                        if (!rebuild(quality)) {
                            return kExitFallback;
                        }
                        animator.setCoverFlip(quality != Quality::Low);
                        parallax = std::make_unique<Parallax>(config_.camera, !reduceMotion,
                                                              quality != Quality::Low);
                        camera.setAngles(0, 0);
                        dirty = true;
                    }
                }
                lastFrame = after;
            }

            if (now - lastLog >= kLogIntervalMs) {
                lastLog = now;
                runtime_log::infof("[GLES] %s", statistics(intervals, renderTimes).c_str());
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

    void handleKey(const SDL_KeyboardEvent& key, std::vector<UiInput>& inputs) {
        const bool ctrl = (key.mod & SDL_KMOD_CTRL) != 0;
        // Code de touche déjà traduit selon la disposition du clavier (AZERTY...)
        const std::string name = cdp3d::keyName(key.key);
        if (name.empty()) {
            return;
        }
        if (!ctrl && (name == "f" || name == "F")) {
            const bool full = (SDL_GetWindowFlags(window_.window()) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(window_.window(), !full);
            return;
        }
        inputs.push_back(UiInput{UiInput::Type::Key, name, 0, ctrl});
    }

    bool rebuild(cdp3d::Quality quality) {
        std::string error;
        renderer_->destroy();
        if (!renderer_->create(quality, error)) {
            report(error);
            return false;
        }
        renderer_->setCover(currentCover_);
        return true;
    }

    std::string statistics(const std::vector<double>& intervals,
                           const std::vector<double>& renderTimes) const {
        const double median = cdp3d::percentile(intervals, 0.5);
        char line[256];
        std::snprintf(line, sizeof(line),
                      "%.0f img/s  med %.1f ms  p95 %.1f ms  cpu %.1f ms  %d appels  "
                      "%d sommets  %.1f Mo  %s",
                      median > 0 ? 1000.0 / median : 0.0, median,
                      cdp3d::percentile(intervals, 0.95), cdp3d::percentile(renderTimes, 0.5),
                      renderer_->stats().drawCalls, renderer_->vertexCount(),
                      renderer_->gpuBytes() / (1024.0 * 1024.0),
                      cdp3d::qualityName(renderer_->quality()));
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
            report("capture impossible : " + path);
            return;
        }
        std::fwrite(png.data(), 1, png.size(), file);
        std::fclose(file);
    }

    IPlayerEngine* engine_{nullptr};
    cdpui::LayoutModel model_;
    cdp3d::SceneLayout layout_;
    cdp3d::Scene3dConfig config_;
    int columns_{16};
    int rows_{12};
    bool stereo_{false};

    cdp3d::GlWindow window_;
    cdp3d::WindowOptions options_;
    bool videoUsed_{false};
    bool forced_{false};
    std::unique_ptr<cdp3d::SceneRenderer> renderer_;
    std::unique_ptr<cdpui::UiController> controller_;
    // Déclaré en dernier des services : détruit avant le contrôleur
    std::unique_ptr<cdpui::CoverArtService> cover_;

    std::mutex sharedMutex_;
    std::vector<int> spectrum_;
    bool spectrumChanged_{false};
    cdp3d::ImageData coverImage_;
    bool coverChanged_{false};
    cdp3d::ImageData currentCover_;

    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> powered_{false};
    std::atomic<bool> wakePending_{false};
    std::chrono::steady_clock::time_point lastSpectrum_{};
};

} // namespace

DECLARE_PLUGIN(GlesInterfacePlugin)
