#pragma once

// Dessin d'une façade du tuner à partir de son modèle de vue. Ne connaît ni la
// logique ni la fenêtre. Un contexte GL ES 2.0 doit être courant

#include "radio/surface/radio_layout.h"
#include "gles_core/camera.h"
#include "gles_core/painter.h"
#include "radio/ui/radio_view.h"

#include <memory>
#include <string>

namespace radio3d {

struct RadioStyle {
    cdp3d::Finish finish{cdp3d::Finish::Champagne};
    std::string textureDir;   // UTF-8 ; vide : métal calculé
};

class RadioRenderer {
public:
    RadioRenderer(FacadeLayout layout, RadioStyle style);
    ~RadioRenderer();

    bool create(cdp3d::Quality quality, std::string& error);
    void destroy();
    const FacadeLayout& layout() const;
    bool finishMapped() const;

    // Image complète : efface la fenêtre, puis dessine la façade vue de face
    void render(const webradio::RadioView& view, const cdp3d::Camera& camera,
                const cdp3d::Viewport& viewport, double nowMs);
    // Dessin dans une scène déjà préparée (mini-chaîne) : `viewProjection` et
    // `eye` sont exprimés dans le repère de ce boîtier ; `rotation` oriente la
    // lumière. Une façade éteinte a tous ses afficheurs noirs
    void draw(const webradio::RadioView& view, const glm::mat4& viewProjection,
              const glm::vec3& eye, const glm::mat4& rotation, float pixelScale,
              double nowMs);
    // Boîtier derrière la façade, dans la même scène
    void drawBody(const glm::mat4& viewProjection, const glm::vec3& eye,
                  const glm::mat4& rotation, float depth, cdp3d::Rgb color, float roughness);

    // Rotation en cours d'un bouton tenu, pas encore au cran (aimantation)
    void setKnobDrag(const std::string& element, float degrees);

    // true : une animation ou un défilement impose une nouvelle image
    bool needsFrame(const webradio::RadioView& view, double nowMs) const;

    cdp3d::FrameStats stats() const;
    size_t gpuBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace radio3d
