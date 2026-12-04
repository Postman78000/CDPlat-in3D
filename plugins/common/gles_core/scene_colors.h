#pragma once

// Couleurs nommées de la scène (commun/scene.json, « couleurs »), en vecteurs et en octets
#include "plugins/common/ui_pack/scene_constants.h"
#include "surface.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>

namespace cdp3d {

inline glm::vec3 color3(const char* name) {
    const SceneColor c = sceneColor(name);
    return {c.r, c.g, c.b};
}

inline Rgba color4(const char* name) {
    const glm::vec3 c = color3(name);
    const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
    return {byte(c.x), byte(c.y), byte(c.z), 255};
}

} // namespace cdp3d
