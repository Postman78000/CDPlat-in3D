#pragma once

// Le tuner dans l'hôte 3D

#include "radio/surface/radio_interaction.h"
#include "render/radio_scene.h"
#include "plugins/common/host/appliance3d.h"
#include "radio/radio_setup.h"
#include "radio/ui/radio_ui_controller.h"

#include <functional>
#include <memory>
#include <string>

namespace radio3d {

class RadioAppliance : public cdphost::IAppliance3d {
public:
    RadioAppliance(const webradio::RadioSetup& setup, const std::string& textureDir,
                   std::function<void(const std::string&)> requestSwitch,
                   const cdp3d::LayoutRequest& layout = {});
    ~RadioAppliance() override;
    // false : mise en page illisible
    bool valid(std::string& error) const;
    // Change de mise en page (rotation du téléphone, cahier Android EF-AND-30) sans toucher au
    // moteur : la station continue. Un contexte GL est courant. false : l'ancienne mise en page
    // reste en place, ou, si son dessin ne peut être recréé, l'appareil est inutilisable
    bool setLayout(const cdp3d::LayoutRequest& request, cdp3d::Quality quality, std::string& error);
    const cdp3d::LayoutRequest& layoutRequest() const { return request_; }

    std::string id() const override { return "radio"; }
    bool isOn() const override;
    void activate() override;
    void deactivate() override;

    bool createGraphics(cdp3d::Quality quality, std::string& error) override;
    void destroyGraphics() override;
    void pointerDown(cdp3d::Point at, const cdp3d::Camera& camera) override;
    void pointerMove(cdp3d::Point at, const cdp3d::Camera& camera) override;
    void pointerUp(cdp3d::Point at, const cdp3d::Camera& camera) override;
    void pointerCancel() override;
    void wheel(cdp3d::Point at, int direction, const cdp3d::Camera& camera) override;
    void key(const std::string& name, bool ctrl, bool shift) override;
    bool handleBack() override;
    void activateIdle() override;
    bool pointerActive() const override;
    std::string commandAt(cdp3d::Point at, const cdp3d::Camera& camera) const override;
    std::array<float, 3> eqInk() const override {
        return {layout_.lcdColor.r, layout_.lcdColor.g, layout_.lcdColor.b};
    }
    bool update(double nowMs) override;
    bool animating(double nowMs) const override;
    bool needsFrame(double nowMs) const override;
    void render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport,
                double nowMs) override;
    std::vector<glm::vec3> boundingPoints() const override;
    void drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera& camera,
                     double nowMs) override;
    // Boîtier de même taille et de même matière que celui du lecteur de CD
    void setBody(const cdp3d::SequenceConfig& body, float frontHeight) {
        body_ = body;
        frontHeight_ = frontHeight;
    }
    std::string statistics() const override;
    bool quitRequested() const override;

    // Façade et modèle de vue, pour la mini-chaîne
    RadioRenderer& renderer() { return *renderer_; }
    const webradio::RadioView& view() const { return view_; }

private:
    void send(const Inputs& inputs);
    // Lit la mise en page de `shape` dans `out`
    bool readLayout(const cdp3d::LayoutRequest& request, FacadeLayout& out, std::string& error) const;
    // Installe `layout` avec un dessin et des contacts neufs (graphismes à créer)
    void useLayout(FacadeLayout layout, const cdp3d::LayoutRequest& request);

    webradio::RadioSetup setup_;
    std::string textureDir_;
    cdp3d::LayoutRequest request_;
    FacadeLayout layout_;
    std::string layoutError_;
    std::unique_ptr<webradio::RadioEngine> engine_;
    std::unique_ptr<webradio::RadioUiController> controller_;
    std::unique_ptr<RadioInteraction> interaction_;
    std::unique_ptr<RadioRenderer> renderer_;
    webradio::RadioView view_;
    std::string signature_;
    cdp3d::SequenceConfig body_;
    float frontHeight_{14};
};

} // namespace radio3d
