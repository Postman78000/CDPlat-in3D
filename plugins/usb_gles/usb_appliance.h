#pragma once

// Le lecteur USB dans l'hôte 3D

#include "plugins/common/host/appliance3d.h"
#include "render/usb_scene.h"
#include "usb/surface/key_sequence.h"
#include "usb/surface/usb_interaction.h"
#include "usb/ui/usb_setup.h"

#include <functional>
#include <memory>
#include <string>

namespace usb3d {

class UsbAppliance : public cdphost::IAppliance3d {
public:
    // `finish` et `textureDir` : ceux du lecteur de CD ; `requestSwitch` reçoit « cd » ou
    // « radio » ; `wake` réveille la boucle de l'hôte, depuis tout fil
    UsbAppliance(cdp3d::Finish finish, const std::string& textureDir,
                 std::function<void(const std::string&)> requestSwitch, std::function<void()> wake,
                 const std::string& decoderMessages = {}, const cdp3d::LayoutRequest& layout = {});
    ~UsbAppliance() override;
    // false : mise en page illisible ou base inutilisable
    bool valid(std::string& error) const;
    // Change de mise en page (rotation du téléphone, cahier Android EF-AND-30) sans toucher au
    // moteur : la lecture continue. Un contexte GL est courant. false : l'ancienne mise en page
    // reste en place, ou, si son dessin ne peut être recréé, l'appareil est inutilisable
    bool setLayout(const cdp3d::LayoutRequest& request, cdp3d::Quality quality, std::string& error);
    const cdp3d::LayoutRequest& layoutRequest() const { return request_; }

    std::string id() const override { return "usb"; }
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
    bool ownSequence(double nowMs, float& recoil, bool& returning) const override;
    bool ownSequenceInPlace() const override { return true; }
    bool ownAngles(float& yawDeg, float& pitchDeg) const override;
    bool update(double nowMs) override;
    bool animating(double nowMs) const override;
    bool needsFrame(double nowMs) const override;
    void render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport, double nowMs) override;
    void drawOverlay(const cdp3d::Viewport& viewport, double nowMs) override;
    bool overlayOpen() const override;
    std::vector<glm::vec3> boundingPoints() const override;
    void drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera& camera,
                     double nowMs) override;
    // Boîtier de même taille et de même matière que celui du lecteur de CD
    void setBody(const cdp3d::SequenceConfig& body, float frontHeight) {
        body_ = body;
        frontHeight_ = frontHeight;
    }
    // Mouvements réduits (--reduce-motion) : la clé apparaît et disparaît sans animation
    void setReduceMotion(bool reduce) { reduceMotion_ = reduce; }
    std::string statistics() const override;
    bool quitRequested() const override;

    UsbRenderer& renderer() { return *renderer_; }
    const cdpusb::UsbView& view() const { return view_; }

private:
    void send(const usbsurf::Inputs& inputs);
    // Insertion et retrait de la clé : suit la vue (EF-ANI-03 à 07)
    void followKey(double nowMs);
    usbsurf::KeyPose keyPose(double nowMs) const;
    // Lit la mise en page de `shape` dans `out`
    bool readLayout(const cdp3d::LayoutRequest& request, usbsurf::FacadeLayout& out,
                    std::string& error) const;
    // Installe `layout` avec un dessin et des contacts neufs (graphismes à créer)
    void useLayout(usbsurf::FacadeLayout layout, const cdp3d::LayoutRequest& request);

    cdp3d::Finish finish_{cdp3d::Finish::Champagne};
    std::string textureDir_;
    cdp3d::LayoutRequest request_;
    usbsurf::FacadeLayout layout_;
    std::string layoutError_;
    std::unique_ptr<cdpusb::UsbRuntime> runtime_;
    std::unique_ptr<usbsurf::UsbInteraction> interaction_;
    std::unique_ptr<UsbRenderer> renderer_;
    cdpusb::UsbView view_;
    std::string signature_;
    cdp3d::SequenceConfig body_;
    float frontHeight_{14};
    std::string runtimeError_;

    usbsurf::KeyShow keyShow_;
    bool displayed_{false};        // affiché et mis en marche par la bascule
    bool reduceMotion_{false};
    double now_{0};
};

} // namespace usb3d
