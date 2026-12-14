#pragma once

// Dessin de la façade du lecteur USB à partir de son modèle de vue. Ne connaît ni la
// logique ni la fenêtre. Un contexte GL ES 2.0 doit être courant

#include "gles_core/camera.h"
#include "gles_core/painter.h"
#include "usb/surface/usb_layout.h"
#include "usb/ui/usb_view.h"

#include <memory>
#include <string>
#include <vector>

namespace usb3d {

struct UsbStyle {
    cdp3d::Finish finish{cdp3d::Finish::Champagne};
    std::string textureDir;   // UTF-8 ; vide : métal calculé
};

class UsbRenderer {
public:
    UsbRenderer(usbsurf::FacadeLayout layout, UsbStyle style);
    ~UsbRenderer();

    bool create(cdp3d::Quality quality, std::string& error);
    void destroy();
    const usbsurf::FacadeLayout& layout() const;
    bool finishMapped() const;

    // Image complète : efface la fenêtre, puis dessine la façade vue de face
    void render(const cdpusb::UsbView& view, const cdp3d::Camera& camera,
                const cdp3d::Viewport& viewport, double nowMs);
    // Dessin dans une scène déjà préparée (mini-chaîne) : `viewProjection` et `eye` sont
    // exprimés dans le repère de ce boîtier. Une façade en veille a tous ses afficheurs noirs
    void draw(const cdpusb::UsbView& view, const glm::mat4& viewProjection, const glm::vec3& eye,
              const glm::mat4& rotation, float pixelScale, double nowMs);
    // Carrousel des pochettes (issue #28) : par-dessus tout, sur toute la fenêtre de
    // `windowWidth` x `windowHeight` pixels (le viewport GL devient la fenêtre entière). `area` :
    // la zone visible de la fenêtre, en coordonnées de scène. Ne dessine rien hors du carrousel
    void drawOverlay(const cdpusb::UsbView& view, const usbsurf::Rect& area, int windowWidth, int windowHeight,
                     double nowMs);
    // Boîtier derrière la façade, dans la même scène
    void drawBody(const glm::mat4& viewProjection, const glm::vec3& eye, const glm::mat4& rotation,
                  float depth, cdp3d::Rgb color, float roughness);

    // Clé à dessiner dans le port (EF-ANI-01) : position, fondu et nom gravé. À fournir avant
    // chaque image ; une clé invisible ne dessine rien
    void setKey(const usbsurf::KeyPose& pose, const std::string& name);
    // Points à garder à l'écran pendant la séquence : la clé à la fin de son approche, dans le repère du boîtier
    // (EF-ANI-03 : cadrage automatique)
    std::vector<glm::vec3> keyPoints() const;

    // true : une animation, un clignotement ou un défilement impose une nouvelle image
    bool needsFrame(const cdpusb::UsbView& view, double nowMs) const;

    cdp3d::FrameStats stats() const;
    size_t gpuBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace usb3d
