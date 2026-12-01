#pragma once

// Maillages générés par le code. Coordonnées monde : x à droite, y en haut,
// z vers l'utilisateur ; la face avant de la façade est en z = 0.
// Les triangles tournent dans le sens direct vus de leur côté visible.

#include "scene_config.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace cdp3d {

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;   // index 16 bits (OpenGL ES 2.0)

    void append(const MeshData& other);
};

using Outline = std::vector<glm::vec2>;

// Contour d'un rectangle arrondi, centré en (0,0), sens direct
Outline roundedRect(float width, float height, float radius, int segments);
Outline circle(float radius, int segments);
Outline translated(const Outline& outline, glm::vec2 offset);

// Bande entre deux contours de même nombre de points, placés à des hauteurs
// différentes. `outward` : normales tournées vers l'extérieur du contour.
void addBand(MeshData& mesh, const Outline& from, float zFrom, const Outline& to, float zTo,
             bool outward, bool smoothProfile = true);
// Surface plane tournée vers +z, avec des trous (triangulation par earcut)
void addFlat(MeshData& mesh, const Outline& outer, const std::vector<Outline>& holes, float z);

// Solide extrudé et chanfreiné centré en (0,0) : face avant en z = `top`,
// flancs jusqu'à z = `bottom`. uv de la face avant : 0..1, origine en haut à gauche
MeshData extrudedPlate(float width, float height, float radius, float bevel, float top,
                       float bottom, int segments);

// Rectangle plat centré en (0,0) en z = 0, uv 0..1 (origine en haut à gauche)
MeshData quad(float width, float height);

struct Opening {
    glm::vec2 center;    // monde
    float width{0};
    float height{0};
    float radius{0};
    float depth{0};
    float chamfer{0};
    bool outsideShadeOnly{false};   // ombre autour du bord, rien à l'intérieur
};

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

// Boîtier derrière la façade : parois et fond d'un parallélépipède de la largeur
// et de la hauteur de la façade, jusqu'à z = -depth. Même contour qu'elle :
// `segments` doit être celui de buildFacade
MeshData buildPlayerBody(const Scene3dConfig& config, float depth, int segments);

// Segments de l'égaliseur : uv = (colonne, rangée), normale inutilisée
MeshData equalizerMesh(const SceneLayout& layout);

// Anneau plat (têtes de vis, appui long)
MeshData disc(float radius, float z, int segments);

} // namespace cdp3d
