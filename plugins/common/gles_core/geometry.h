#pragma once

// Maillages générés par le code. Coordonnées monde : x à droite, y en haut,
// z vers l'utilisateur ; la face avant de la façade est en z = 0.
// Les triangles tournent dans le sens direct vus de leur côté visible.

#include "types.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace cdp3d {

// Format de la scène en cours de dessin ou de construction (fil appelant seulement). Standard
// par défaut ; chaque appareil le fixe le temps de ses appels. Les fonctions sans paramètre de
// format (mise en place d'un rectangle, ombres de façade, uv) l'utilisent.
SceneFormat currentFormat();

class FormatScope {
public:
    explicit FormatScope(SceneFormat format);
    ~FormatScope();
    FormatScope(const FormatScope&) = delete;
    FormatScope& operator=(const FormatScope&) = delete;

private:
    SceneFormat saved_;
};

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

// Quatre pieds d'un appareil (EF-PILE-03b) : 100 x 40 unités vus de face, à 80 unités de chaque
// bord, deux à l'avant et deux à l'arrière du boîtier de profondeur `depth`. Repère de
// l'appareil : y = 0 est son dessous, les pieds occupent y de -40 à 0
MeshData applianceFeet(SceneFormat format, float depth, int segments);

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

// Même solide, percé d'une ouverture rectangulaire à bords arrondis. `hole` : centre relatif au
// centre du solide, largeur, hauteur, rayon (les autres champs sont ignorés). Les parois de
// l'ouverture ne sont pas générées : voir openingWalls
MeshData extrudedPlateWithOpening(float width, float height, float radius, float bevel, float top,
                                  float bottom, const Opening& hole, int segments);

// Parois d'une ouverture, de z = `top` à z = `bottom`, tournées vers l'intérieur
MeshData openingWalls(const Opening& hole, float top, float bottom, int segments);

// Tête de vis à six pans, centrée en `at` (monde), face en z = 2,5
MeshData screwHead(glm::vec2 at, float radius = 11.0f);

// Plaque de façade 1024x600 percée de fenêtres : face et bords en `face`, lèvres
// en légère saillie autour de chaque ouverture en `lips` (largeur nulle : aucune)
struct PlateMeshes {
    MeshData face;
    MeshData lips;
};
PlateMeshes piercedPlate(const std::vector<Opening>& openings, float cornerRadius, float bevel,
                         float thickness, float lipWidth, int segments);
// Même plaque pour un autre format de scène ; la version ci-dessus est ce même appel en
// format standard
PlateMeshes piercedPlate(const std::vector<Opening>& openings, float cornerRadius, float bevel,
                         float thickness, float lipWidth, int segments, SceneFormat format);

// Bouton rotatif moleté centré en (0,0), posé en z = 0 : jupe de `teeth` stries
// jusqu'à `height`, chanfrein, et capuchon légèrement en saillie, uv 0..1 sur
// son diamètre
struct KnobMeshes {
    MeshData skirt;
    MeshData cap;
    float capRadius{0};
    float capTop{0};
};
KnobMeshes knobMeshes(float radius, float height, int teeth, int segments);

// Boîtier derrière la façade : parois et fond d'un parallélépipède de la largeur
// et de la hauteur de la façade, jusqu'à z = -depth. Même contour qu'elle :
// `cornerRadius`, `thickness` et `segments` doivent être ceux de la façade
MeshData buildPlayerBody(float cornerRadius, float thickness, float depth, int segments);
MeshData buildPlayerBody(float cornerRadius, float thickness, float depth, int segments,
                         SceneFormat format);

// Segments de l'égaliseur : uv = (colonne, rangée), normale inutilisée
MeshData equalizerMesh(const Rect& area, int columns, int rows);
MeshData equalizerMesh(const Rect& area, int columns, int rows, SceneFormat format, bool centered = false);

// Anneau plat (têtes de vis, appui long)
MeshData disc(float radius, float z, int segments);

} // namespace cdp3d
