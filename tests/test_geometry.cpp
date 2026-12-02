// Générateurs de maillages et de textures
#include "gles_test_data.h"
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/facade.h"
#include "../plugins/common/gles_core/geometry.h"
#include "../plugins/common/gles_core/texgen.h"

#include <cmath>

using namespace cdp3d;

namespace {

// Normales unitaires, index valides, pas de triangle dégénéré, et orientation
// des triangles cohérente avec les normales
void checkMesh(const MeshData& mesh, const char* name) {
    CHECK(!mesh.indices.empty());
    CHECK(mesh.indices.size() % 3 == 0);
    int badNormals = 0, badIndices = 0, degenerate = 0, inverted = 0;
    for (const Vertex& v : mesh.vertices) {
        badNormals += std::abs(glm::length(v.normal) - 1.0f) > 1e-3f ? 1 : 0;
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        if (mesh.indices[i] >= mesh.vertices.size() ||
            mesh.indices[i + 1] >= mesh.vertices.size() ||
            mesh.indices[i + 2] >= mesh.vertices.size()) {
            ++badIndices;
            continue;
        }
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 face = glm::cross(b.position - a.position, c.position - a.position);
        if (glm::length(face) < 1e-5f) {
            ++degenerate;
        } else if (glm::dot(face, a.normal + b.normal + c.normal) < 0) {
            ++inverted;
        }
    }
    if (badNormals || badIndices || degenerate || inverted) {
        std::fprintf(stderr, "%s : normales %d, index %d, degeneres %d, inverses %d\n", name,
                     badNormals, badIndices, degenerate, inverted);
        ++g_testFailures;
    }
}

// Aire des triangles plats situés à la hauteur z
float flatArea(const MeshData& mesh, float z) {
    float area = 0;
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        if (a.position.z == z && b.position.z == z && c.position.z == z && a.normal.z > 0.99f &&
            b.normal.z > 0.99f && c.normal.z > 0.99f) {
            area += glm::length(glm::cross(b.position - a.position, c.position - a.position)) / 2;
        }
    }
    return area;
}

} // namespace

int main() {
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readResources(), layout, config, error));

    const MeshData plate = extrudedPlate(123, 74, 10, 2, 14, -6, 7);
    checkMesh(plate, "bouton");
    // Face avant : rectangle arrondi réduit du chanfrein
    CHECK(std::abs(flatArea(plate, 14) - (119 * 70 - (4 - 3.14159f) * 64)) < 5);
    for (const Vertex& v : plate.vertices) {
        CHECK(v.position.z >= -6 && v.position.z <= 14);
        CHECK(std::abs(v.position.x) <= 61.51f && std::abs(v.position.y) <= 37.01f);
    }

    checkMesh(quad(1, 1), "quad");
    checkMesh(disc(9, 2, 24), "disque");

    for (const int segments : {4, 8}) {
        const FacadeMeshes facade = buildFacade(layout, config, segments);
        checkMesh(facade.face, "facade");
        checkMesh(facade.floors, "fonds");
        checkMesh(facade.lips, "levres");
        checkMesh(facade.screws, "vis");
        // 10 boutons, fenêtre LCD, pochette et tiroir
        CHECK(facade.openings.size() == 13);
        CHECK(facade.hasDrawer);
        // Les ouvertures sont percées : l'aire de la face est celle de la plaque
        // moins celle des trous, coins arrondis compris (aux segments près)
        float holes = 0;
        for (const Opening& o : facade.openings) {
            const float radius = o.radius + o.chamfer;
            holes += (o.width + 2 * o.chamfer) * (o.height + 2 * o.chamfer) -
                     0.858f * radius * radius;
        }
        const float corner = config.facadeShape.cornerRadius - config.facadeShape.bevel;
        const float plateArea =
            (kSceneWidth - 6) * (kSceneHeight - 6) - 0.858f * corner * corner;
        const float gap = std::abs(flatArea(facade.face, 0) - (plateArea - holes));
        std::printf("aire de la face : ecart %.0f\n", gap);
        CHECK(gap < (segments >= 8 ? 400.0f : 1200.0f));
    }

    // Un tiroir qui recouvre un bouton est ignoré
    Scene3dConfig overlapping = config;
    overlapping.facadeShape.drawer = {20, 460, 300, 100};
    CHECK(buildFacade(layout, overlapping, 4).openings.size() == 12);

    const MeshData equalizer =
        equalizerMesh(layout.equalizer, layout.equalizerColumns, layout.equalizerRows);
    CHECK(equalizer.vertices.size() == 16 * 12 * 4);
    CHECK(equalizer.indices.size() == 16 * 12 * 6);
    for (const Vertex& v : equalizer.vertices) {
        CHECK(v.position.x >= layout.equalizer.x - 0.01f);
        CHECK(v.position.x <= layout.equalizer.x + layout.equalizer.w + 0.01f);
        CHECK(v.uv.x >= 0 && v.uv.x <= 15 && v.uv.y >= 0 && v.uv.y <= 11);
    }

    // Textures : déterministes et raccordables
    const ImageData brushed = brushedMetal(128, false, 42);
    CHECK(brushed.rgba == brushedMetal(128, false, 42).rgba);
    CHECK(brushed.rgba != brushedMetal(128, false, 43).rgba);
    double seam = 0, inside = 0;
    for (int y = 0; y < 128; ++y) {
        seam += std::abs(brushed.at(0, y)[0] - brushed.at(127, y)[0]);
        inside += std::abs(brushed.at(63, y)[0] - brushed.at(64, y)[0]);
    }
    CHECK(seam <= inside * 2 + 128);

    const ImageData atlas = iconAtlas(64);
    CHECK(atlas.width == 256 && atlas.height == 192);
    for (const char* name : {"play", "stop", "previous", "next", "eject", "power", "bluetooth",
                             "tuner", "usb"}) {
        const int index = iconIndex(name);
        CHECK(index >= 0);
        int lit = 0, border = 0;
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) {
                const uint8_t mask =
                    atlas.at((index % 4) * 64 + x, (index / 4) * 64 + y)[0];
                lit += mask > 128 ? 1 : 0;
                if (x < 2 || y < 2 || x > 61 || y > 61) {
                    border += mask > 0 ? 1 : 0;
                }
            }
        }
        CHECK(lit > 150);     // l'icône est tracée
        CHECK(border == 0);   // et ne déborde pas de sa case
    }
    CHECK(iconIndex("inconnu") == -1);

    const ImageData shading = facadeOcclusion(256, 150, buildFacade(layout, config, 4).openings);
    CHECK(shading.at(2, 75)[0] > 250);          // loin de toute ouverture
    CHECK(shading.at(165, 79)[0] < 250);        // dans la fenêtre LCD
    return TEST_RESULT();
}
