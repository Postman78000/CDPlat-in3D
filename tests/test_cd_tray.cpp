// Tiroir CD : maillages, cotes et raccord avec la façade (le mouvement est
// vérifié par test_player_sequence)
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/facade.h"
#include "../plugins/common/gles_core/camera.h"
#include "../plugins/player_champagne_gles/core/cd_tray.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace cdp3d;

namespace {

void checkMesh(const MeshData& mesh) {
    CHECK(!mesh.indices.empty() && mesh.indices.size() % 3 == 0);
    CHECK(mesh.vertices.size() <= 65535);
    int badNormals = 0, badUvs = 0, badWinding = 0;
    for (const Vertex& v : mesh.vertices) {
        badNormals += std::abs(glm::length(v.normal) - 1.0f) > 1e-3f;
        badUvs += !(v.uv.x >= -0.001f && v.uv.x <= 1.001f && v.uv.y >= -0.001f &&
                    v.uv.y <= 1.001f);
    }
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 side = glm::cross(b.position - a.position, c.position - a.position);
        badWinding += glm::dot(side, a.normal + b.normal + c.normal) < 0;
    }
    CHECK(badNormals == 0);
    CHECK(badUvs == 0);
    CHECK(badWinding == 0);
}

template <typename Visit>
void eachVertex(const CdTrayMeshes& tray, const glm::mat4& node, Visit visit) {
    for (const MeshData* mesh : {&tray.face, &tray.faceEdge, &tray.body, &tray.recess}) {
        for (const Vertex& v : mesh->vertices) {
            visit(glm::vec3(node * glm::vec4(v.position, 1.0f)));
        }
    }
}

} // namespace

int main() {
    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(content.str(), layout, config, error));
    const CdTrayConfig& cfg = config.tray;

    const FacadeMeshes facade = buildFacade(layout, config, 8);
    CHECK(facade.hasDrawer);
    const Opening opening = facade.openings.back();
    const CdTrayDimensions size = cdTrayDimensions(cfg, opening);
    const CdTrayMeshes tray = buildCdTray(cfg, opening, 8);
    checkMesh(tray.face);
    checkMesh(tray.faceEdge);
    checkMesh(tray.body);
    checkMesh(tray.recess);
    std::printf("plateau %.0f x %.0f, logement %.0f, course %.0f ; %zu sommets\n",
                size.plateWidth, size.plateDepth, 2 * size.discRadius, size.travel,
                tray.face.vertices.size() + tray.body.vertices.size() +
                    tray.recess.vertices.size());

    // Partie interne à 95 % de l'ouverture ; logement d'un CD de 12 cm
    CHECK(std::abs(size.plateWidth - 0.95f * opening.width) < 0.01f);
    CHECK(std::abs(2 * size.discRadius / size.unitsPerMm - 120.0f) <= 0.5f);
    CHECK(2 * size.discRadius <= size.plateWidth);
    CHECK(size.smallRadius > 0 && size.smallRadius < size.discRadius);

    // Disque : 120 mm, percé au centre, 1 mm d'épaisseur
    const MeshData cd = buildCdDisc(cfg, opening);
    checkMesh(cd);
    float outer = 0, inner = 1e9f, low = 1e9f, high = -1e9f;
    for (const Vertex& v : cd.vertices) {
        const float r = std::hypot(v.position.x, v.position.z);
        outer = std::max(outer, r);
        inner = std::min(inner, r);
        low = std::min(low, v.position.y);
        high = std::max(high, v.position.y);
    }
    CHECK(std::abs(2 * outer / size.unitsPerMm - 120.0f) < 0.01f);
    CHECK(std::abs(2 * inner / size.unitsPerMm - 15.0f) < 0.01f);
    CHECK(std::abs((high - low) / size.unitsPerMm - 1.0f) < 0.01f);
    std::printf("echelle %.2f unites par mm ; ouverture %.1f mm ; disque %zu sommets\n",
                size.unitsPerMm, opening.width / size.unitsPerMm, cd.vertices.size());

    // Fermé : face affleurante, au contour exact du trou ; rien ne dépasse
    const glm::mat4 closed = cdTrayNode(cfg, opening, {});
    float front = -1e9f, left = 1e9f, right = -1e9f;
    eachVertex(tray, closed, [&](const glm::vec3& p) {
        front = std::max(front, p.z);
        left = std::min(left, p.x);
        right = std::max(right, p.x);
    });
    CHECK(std::abs(front) < 1e-3f);
    const float gap = cdTrayFaceGap(cfg, opening);
    CHECK(gap >= 4.0f);   // la rainure dessine le tiroir fermé
    CHECK(std::abs((right - left) - (opening.width + 2 * (opening.chamfer - gap))) < 0.01f);
    // La face couvre encore le dessus du plateau
    float faceTop = -1e9f;
    for (const MeshData* mesh : {&tray.face, &tray.faceEdge}) {
        for (const Vertex& v : mesh->vertices) {
            faceTop = std::max(faceTop, v.position.y);
        }
    }
    CHECK(faceTop >= cfg.plateTop - 1e-3f);
    // Rainure : dans l'ouverture, en retrait de la façade, et plus large que la face
    checkMesh(tray.groove);
    float grooveWidth = 0, grooveFront = -1e9f, grooveBack = 1e9f;
    for (const Vertex& v : tray.groove.vertices) {
        grooveWidth = std::max(grooveWidth, 2 * std::abs(v.position.x));
        grooveFront = std::max(grooveFront, v.position.z);
        grooveBack = std::min(grooveBack, v.position.z);
    }
    CHECK(grooveWidth <= opening.width && grooveWidth > right - left);
    CHECK(grooveFront <= -opening.chamfer + 1e-3f && grooveBack > -opening.depth);

    // Sans jeu : face au contour exact du trou, sans rainure
    CdTrayConfig joined = cfg;
    joined.faceGap = 0;
    const CdTrayMeshes flush = buildCdTray(joined, opening, 8);
    CHECK(flush.groove.indices.empty());
    float flushWidth = 0;
    for (const MeshData* mesh : {&flush.face, &flush.faceEdge}) {
        for (const Vertex& v : mesh->vertices) {
            flushWidth = std::max(flushWidth, 2 * std::abs(v.position.x));
        }
    }
    CHECK(std::abs(flushWidth - (opening.width + 2 * opening.chamfer)) < 0.01f);
    // Un jeu trop grand est limité, un jeu négatif ignoré
    joined.faceGap = 100;
    CHECK(opening.height / 2 + opening.chamfer - cdTrayFaceGap(joined, opening) >=
          cfg.plateTop - 1e-3f);
    joined.faceGap = -3;
    CHECK(cdTrayFaceGap(joined, opening) == 0);
    // uv de la face avant = uv de la façade au même endroit
    int shifted = 0;
    for (const MeshData* mesh : {&tray.face, &tray.faceEdge}) {
        for (const Vertex& v : mesh->vertices) {
            const glm::vec3 world(closed * glm::vec4(v.position, 1.0f));
            shifted += std::abs(v.uv.x - world.x / kSceneWidth) > 1e-5f ||
                       std::abs(v.uv.y - (1.0f - world.y / kSceneHeight)) > 1e-5f;
        }
    }
    CHECK(shifted == 0);

    return TEST_RESULT();
}
