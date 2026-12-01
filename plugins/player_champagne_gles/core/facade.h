#pragma once

// Façade du lecteur de CD : ouvertures des boutons, des fenêtres et du tiroir

#include "gles_core/geometry.h"
#include "scene_config.h"

namespace cdp3d {

struct FacadeMeshes {
    MeshData face;      // plaque percée, bords et parois des ouvertures
    MeshData floors;    // fonds des ouvertures des boutons et du tiroir
    MeshData lips;      // lèvres chromées des fenêtres LCD et pochette
    MeshData screws;    // têtes de vis
    std::vector<Opening> openings;
    bool hasDrawer{false};   // l'ouverture du tiroir est alors la dernière
};

// Hauteurs des fonds : LCD et pochette
constexpr float kLcdDepth = 8.0f;
constexpr float kCoverDepth = 10.0f;
constexpr float kDrawerDepth = 7.0f;

FacadeMeshes buildFacade(const SceneLayout& layout, const Scene3dConfig& config, int segments);

} // namespace cdp3d
