#pragma once

// Pieds des appareils de la pile (cahier « Format compact et mode pile », EF-PILE-03b) : quatre
// pieds noirs mats sous chaque appareil. Ils appartiennent à la pile et suivent leur appareil dans
// toutes les séquences ; ils ne sont pas tactiles

#include "gfx.h"
#include "stack.h"
#include "types.h"

#include <string>

namespace cdp3d {

class FeetRenderer {
public:
    // `format` : format de l'appareil ; `depth` : profondeur de son boîtier. Un contexte GL ES doit
    // être courant
    bool create(SceneFormat format, float depth, std::string& error);
    void destroy();
    bool ready() const { return feet_.vertexCount() > 0; }
    // Dessine les pieds dans le repère d'un boîtier de la pile
    void draw(const StackFrame& frame);
    // Points à garder à l'écran : les coins des pieds, dans le repère du boîtier
    std::vector<glm::vec3> points() const;

private:
    Program program_;
    Mesh feet_;
    SceneFormat format_;
    float depth_{0};
    FrameStats stats_;
};

} // namespace cdp3d
