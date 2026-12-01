#pragma once

// Dessin de la façade. Ne dépend ni de SDL ni du contrôleur : il affiche un
// modèle de vue, à un instant donné. Un contexte GL ES 2.0 doit être courant.

#include "gles_core/gfx.h"
#include "../core/animator.h"
#include "gles_core/stack.h"
#include "gles_core/camera.h"
#include "../core/popup_layout.h"
#include "gles_core/quality.h"

#include <memory>
#include <string>
#include <vector>

namespace cdp3d {

class SceneRenderer {
public:
    SceneRenderer(const SceneLayout& layout, const Scene3dConfig& config);
    ~SceneRenderer();

    // Génère toute la géométrie et les textures du niveau demandé. Peut être
    // rappelée (changement de qualité, perte du contexte).
    bool create(Quality quality, std::string& error);
    void destroy();
    Quality quality() const;
    // Textures de finition en service ; sinon `finishWarning` dit pourquoi
    bool finishMapped() const;
    const std::string& finishWarning() const;

    // Pochette décodée, côtés en puissances de 2 ; image vide : aucune
    void setCover(const ImageData& cover);
    void setSpectrum(const std::vector<int>& levels, double nowMs);
    // Surimpression de débogage ; chaîne vide : masquée
    void setOverlay(const std::string& text);

    // true si un contenu défilant ou décroissant impose une nouvelle image
    bool needsFrame(const ViewState& view, double nowMs) const;
    void render(const ViewState& view, const Animator& animator, const Camera& camera,
                const Viewport& viewport, double nowMs);

    // Dessin du boîtier, de sa façade et du tiroir dans une pile de boîtiers déjà
    // préparée (mini-chaîne) : sans effacement, ni popups
    void renderInScene(const ViewState& view, const Animator& animator, const Camera& camera,
                       const StackFrame& frame, double nowMs);
    // Points à garder à l'écran : boîtier et tiroir entièrement sorti
    std::vector<glm::vec3> boundingPoints() const;

    const FrameStats& stats() const { return stats_; }
    int vertexCount() const;
    size_t gpuBytes() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    FrameStats stats_;
};

} // namespace cdp3d
