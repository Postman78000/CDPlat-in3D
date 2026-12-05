#pragma once

// Le lecteur de CD dans l'hôte 3D

#include "core/animator.h"
#include "core/interaction.h"
#include "render/scene.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/host/appliance3d.h"
#include "plugins/player_champagne_web/layout_model.h"
#include "plugins/player_champagne_web/ui_controller.h"
#include "core/plugin_interface.h"

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdp3d {

class CdAppliance : public cdphost::IAppliance3d {
public:
    // `wake` réveille la boucle de l'hôte, depuis tout thread
    CdAppliance(IPlayerEngine& engine, std::function<void()> wake);
    ~CdAppliance() override;

    // Ressources et réglages ; false : `error` précise la cause
    bool load(std::string& error);
    // Branche la logique d'écran sur le moteur, une fois l'interface prête
    void connect(std::function<void(const std::string&)> requestSwitch, bool reduceMotion);
    void disconnect();

    const Scene3dConfig& config() const { return config_; }
    const SceneLayout& layout() const { return layout_; }
    // Format compact seulement : utilisateur gaucher (blocs échangés)
    bool leftHanded() const { return leftHanded_; }
    SceneRenderer& renderer() { return *renderer_; }
    Quality quality() const { return renderer_->quality(); }
    // Image d'une scène au repos, pour la mesure de démarrage
    void renderBenchmarkFrame(const Camera& camera, const Viewport& viewport, double nowMs);

    std::string id() const override { return "cd"; }
    bool isOn() const override;
    void activate() override;
    void deactivate() override;
    // La séquence du tiroir et du disque fait partie de sa mise sous tension
    bool startsBeforeAnimation() const override { return true; }

    bool createGraphics(Quality quality, std::string& error) override;
    void destroyGraphics() override;
    void pointerDown(Point at, const Camera& camera) override;
    void pointerMove(Point at, const Camera& camera) override;
    void pointerUp(Point at, const Camera& camera) override;
    void pointerCancel() override;
    void wheel(Point at, int direction, const Camera& camera) override;
    void key(const std::string& name, bool ctrl, bool shift) override;
    bool pointerActive() const override { return interaction_->pointerActive(); }
    std::string commandAt(Point at, const Camera& camera) const override {
        return interaction_->hitTest(at, view_, camera);
    }
    std::array<float, 3> eqInk() const override {
        const Rgb color = config_.style("play").ledOn;
        return {color.r, color.g, color.b};
    }
    bool contactsBlocked() const override;
    bool update(double nowMs) override;
    bool animating(double nowMs) const override;
    bool needsFrame(double nowMs) const override;
    void render(const Camera& camera, const Viewport& viewport, double nowMs) override;
    std::vector<glm::vec3> boundingPoints() const override {
        return renderer_->boundingPoints();
    }
    void drawInScene(const StackFrame& frame, const Camera& camera, double nowMs) override;
    bool ownSequence(double nowMs, float& recoil, bool& returning) const override;
    void setOverlay(const std::string& text) override { renderer_->setOverlay(text); }
    std::string statistics() const override;
    bool quitRequested() const override;
    bool background() override;

private:
    void send(const std::vector<cdpui::UiInput>& inputs);

    IPlayerEngine& engine_;
    std::function<void()> wake_;
    cdpui::LayoutModel model_;
    SceneLayout layout_;
    bool leftHanded_{false};
    Scene3dConfig config_;
    int columns_{16};
    int rows_{12};
    bool stereo_{false};
    bool reduceMotion_{false};

    std::unique_ptr<SceneRenderer> renderer_;
    std::unique_ptr<cdpui::UiController> controller_;
    std::unique_ptr<Interaction> interaction_;
    std::unique_ptr<Animator> animator_;
    // Déclaré après les autres services : détruit avant le contrôleur
    std::unique_ptr<cdpui::CoverArtService> cover_;

    ViewState view_;
    nlohmann::json lastModel_;
    Camera lastCamera_;

    std::mutex sharedMutex_;
    std::vector<int> spectrum_;
    bool spectrumChanged_{false};
    ImageData coverImage_;
    bool coverChanged_{false};
    ImageData currentCover_;
    std::atomic<bool> powered_{false};
    std::chrono::steady_clock::time_point lastSpectrum_{};
};

} // namespace cdp3d
