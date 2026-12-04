#include "plugins/common/gles_core/ui_settings.h"
#include "cd_tray.h"

#include "gles_core/anim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace cdp3d {

namespace {

// Les surfaces horizontales sont construites dans un repère "en plan", avec les
// outils de la façade (x ; y vers le fond ; z vers le haut), puis redressées.
// La rotation (x, y, z) -> (x, z, -y) conserve le sens des triangles.
glm::vec3 upright(const glm::vec3& v, float height) { return {v.x, v.z + height, -v.y}; }

// Retourne une surface plane : elle regarde alors du côté opposé
void flip(MeshData& mesh) {
    for (Vertex& v : mesh.vertices) {
        v.normal = -v.normal;
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    }
}

// uv à plat, ramenés au rectangle [origine, origine + taille]
void planarUv(MeshData& mesh, glm::vec2 origin, glm::vec2 size) {
    for (Vertex& v : mesh.vertices) {
        v.uv = (glm::vec2(v.position) - origin) / size;
    }
}

MeshData flat(const Outline& outer, const std::vector<Outline>& holes, float z, glm::vec2 origin,
              glm::vec2 size, bool facingBack = false) {
    MeshData mesh;
    addFlat(mesh, outer, holes, z);
    planarUv(mesh, origin, size);
    if (facingBack) {
        flip(mesh);
    }
    return mesh;
}

// Paroi verticale entre deux hauteurs. addBand range les sommets par paires, un
// par contour : u suit le périmètre, v la hauteur. Le dernier segment, de u
// proche de 1 à u = 0, n'importe pas : les parois ne sont pas texturées
MeshData wall(const Outline& outline, float zFrom, float zTo, bool outward) {
    MeshData mesh;
    addBand(mesh, outline, zFrom, outline, zTo, outward);
    std::vector<float> run(outline.size(), 0.0f);
    for (size_t i = 1; i < outline.size(); ++i) {
        run[i] = run[i - 1] + glm::length(outline[i] - outline[i - 1]);
    }
    const float length = run.back() + glm::length(outline.front() - outline.back());
    for (size_t i = 0; i < mesh.vertices.size(); ++i) {
        mesh.vertices[i].uv = {run[i / 2] / std::max(length, 1.0f), static_cast<float>(i % 2)};
    }
    return mesh;
}

void appendUpright(MeshData& into, MeshData part, float height) {
    for (Vertex& v : part.vertices) {
        v.position = upright(v.position, height);
        v.normal = upright(v.normal, 0.0f);
    }
    into.append(part);
}

Outline reversed(Outline outline) {
    std::reverse(outline.begin(), outline.end());
    return outline;
}

} // namespace

CdTrayDimensions cdTrayDimensions(const CdTrayConfig& config, const Opening& opening) {
    CdTrayDimensions d;
    // Le chariot doit passer par l'ouverture
    d.plateWidth = std::min(opening.width * config.plateWidthRatio, opening.width - 4.0f);
    const float wellMm = config.discMm + config.discClearanceMm;
    d.unitsPerMm = d.plateWidth / (wellMm + 2 * config.rimMm);
    d.discRadius = wellMm / 2 * d.unitsPerMm;
    d.plateDepth = d.plateWidth;
    if (config.smallWell) {
        d.smallRadius = std::min(
            (config.smallDiscMm + config.discClearanceMm) / 2 * d.unitsPerMm,
            d.discRadius - 2.0f);
    }
    d.discCenterZ = -(config.faceThickness + d.plateDepth / 2);
    d.travel = config.travel > 0
                   ? config.travel
                   : config.faceThickness + d.plateDepth + config.travelMargin;
    return d;
}

float cdTrayFaceGap(const CdTrayConfig& config, const Opening& opening) {
    const float room = opening.height / 2 + opening.chamfer - config.plateTop;
    return std::clamp(config.faceGap, 0.0f, std::max(0.0f, room));
}

MeshData buildCdDisc(const CdTrayConfig& config, const Opening& opening) {
    const CdTrayDimensions d = cdTrayDimensions(config, opening);
    const float radius = config.discMm / 2 * d.unitsPerMm;
    const float hole = std::min(config.holeMm / 2 * d.unitsPerMm, radius / 2);
    const float thickness = config.discThicknessMm * d.unitsPerMm;
    const Outline rim = circle(radius, config.segments);
    const Outline inner = circle(hole, config.segments);

    MeshData plan;
    addFlat(plan, rim, {reversed(inner)}, thickness);
    MeshData under;
    addFlat(under, rim, {reversed(inner)}, 0.0f);
    flip(under);
    plan.append(under);
    MeshData edge;
    addBand(edge, rim, 0.0f, rim, thickness, true);
    plan.append(edge);
    MeshData bore;
    addBand(bore, inner, 0.0f, inner, thickness, false);
    plan.append(bore);
    planarUv(plan, {-radius, -radius}, {2 * radius, 2 * radius});

    MeshData mesh;
    appendUpright(mesh, plan, 0.0f);
    return mesh;
}

CdTrayMeshes buildCdTray(const CdTrayConfig& config, const Opening& opening, int cornerSegments,
                         SceneFormat format) {
    CdTrayMeshes out;
    const CdTrayDimensions d = cdTrayDimensions(config, opening);

    // Face avant : le bord extérieur du chanfrein de l'ouverture, moins le jeu
    const float gap = cdTrayFaceGap(config, opening);
    const float width = opening.width + 2 * (opening.chamfer - gap);
    const float height = opening.height + 2 * (opening.chamfer - gap);
    const float radius = std::max(1.0f, opening.radius + opening.chamfer - gap);
    const float bevel = std::clamp(config.faceBevel, 0.0f, config.faceThickness);
    const Outline rim = roundedRect(width, height, radius, cornerSegments);
    const Outline front = roundedRect(width - 2 * bevel, height - 2 * bevel,
                                      std::max(0.5f, radius - bevel), cornerSegments);
    addFlat(out.face, front, {}, 0.0f);
    // Biseau à part : il peut être éclairci pour dessiner le tiroir fermé
    if (bevel > 0) {
        addBand(out.faceEdge, rim, -bevel, front, 0.0f, true);
    }
    for (MeshData* mesh : {&out.face, &out.faceEdge}) {
        for (Vertex& v : mesh->vertices) {
            const glm::vec2 closed = glm::vec2(v.position) + opening.center;
            v.uv = {closed.x / format.width, 1.0f - closed.y / format.height};
        }
    }
    const glm::vec2 faceOrigin(-width / 2, -height / 2);
    out.body.append(wall(rim, -config.faceThickness, -bevel, true));
    out.body.append(flat(rim, {}, -config.faceThickness, faceOrigin, {width, height}, true));

    if (gap > 0) {
        // Juste en avant des surfaces métalliques qu'elle recouvre ; l'écart reste
        // lisible par un tampon de profondeur de 16 bits
        const Outline mouth = roundedRect(opening.width - 2 * cdp3d::sceneConstants().trayLift,
                                          opening.height - 2 * cdp3d::sceneConstants().trayLift, opening.radius,
                                          cornerSegments);
        out.groove.append(flat(mouth, {}, -opening.depth + cdp3d::sceneConstants().trayLift, {-width / 2, -height / 2},
                               {width, height}));
        out.groove.append(wall(mouth, -opening.depth + cdp3d::sceneConstants().trayLift, -opening.chamfer, false));
        // Le contour de l'ouverture déborde la face : uv sans objet, mais bornés
        for (Vertex& v : out.groove.vertices) {
            v.uv = glm::clamp(v.uv, glm::vec2(0.0f), glm::vec2(1.0f));
        }
    }

    // Plateau, en plan : y compté vers le fond à partir de la façade
    const float depthCenter = config.faceThickness + d.plateDepth / 2;
    const Outline plate = translated(roundedRect(d.plateWidth, d.plateDepth, 6, cornerSegments),
                                     {0.0f, depthCenter});
    const Outline well = translated(circle(d.discRadius, config.segments), {0.0f, depthCenter});
    const glm::vec2 planOrigin(-d.plateWidth / 2, config.faceThickness);
    const glm::vec2 planSize(d.plateWidth, d.plateDepth);
    const float thickness = config.plateThickness;
    // Le fond des logements reste dans l'épaisseur du plateau
    const float wellDepth = std::min(config.wellDepth, thickness - 2);
    const float smallDepth =
        std::clamp(config.smallWellDepth, 0.0f, thickness - 1 - wellDepth);
    const float top = config.plateTop;

    appendUpright(out.body, flat(plate, {reversed(well)}, 0.0f, planOrigin, planSize), top);
    appendUpright(out.body, wall(plate, -thickness, 0.0f, true), top);
    appendUpright(out.body, flat(plate, {}, -thickness, planOrigin, planSize, true), top);

    // Trou de l'axe du moteur au centre, et fente de la diode laser vers l'avant, dans le fond
    // le plus bas ; leurs parois descendent jusqu'au dessous du plateau
    std::vector<Outline> holes;
    if (config.spindleHole) {
        const float reach = d.smallRadius > 0 ? d.smallRadius : d.discRadius;
        const float hub = config.spindleMm / 2 * d.unitsPerMm;
        const float slotWidth = config.laserSlotMm * d.unitsPerMm;
        const float slotNear = hub + 8.0f;
        const float slotFar = reach * 0.88f;
        holes.push_back(translated(circle(hub, config.segments), {0.0f, depthCenter}));
        holes.push_back(translated(roundedRect(slotWidth, slotFar - slotNear, slotWidth / 2.2f,
                                               cornerSegments),
                                   {0.0f, depthCenter - (slotNear + slotFar) / 2}));
    }
    const float lowest = (d.smallRadius > 0 && smallDepth > 0) ? -wellDepth - smallDepth : -wellDepth;
    std::vector<Outline> reversedHoles;
    for (const Outline& hole : holes) {
        reversedHoles.push_back(reversed(hole));
        appendUpright(out.recess, wall(hole, -thickness, lowest, false), top);
    }

    appendUpright(out.recess, wall(well, -wellDepth, 0.0f, false), top);
    if (d.smallRadius > 0 && smallDepth > 0) {
        const Outline small =
            translated(circle(d.smallRadius, config.segments), {0.0f, depthCenter});
        appendUpright(out.recess,
                      flat(well, {reversed(small)}, -wellDepth, planOrigin, planSize), top);
        appendUpright(out.recess, wall(small, -wellDepth - smallDepth, -wellDepth, false), top);
        appendUpright(out.recess,
                      flat(small, reversedHoles, -wellDepth - smallDepth, planOrigin, planSize), top);
    } else {
        appendUpright(out.recess, flat(well, reversedHoles, -wellDepth, planOrigin, planSize), top);
    }
    return out;
}

glm::mat4 cdTrayNode(const CdTrayConfig& config, const Opening& opening, const CdTrayPose& pose) {
    const float travel = cdTrayDimensions(config, opening).travel;
    return glm::translate(glm::mat4(1), glm::vec3(opening.center.x, opening.center.y,
                                                  travel * pose.slide));
}

glm::mat4 cdTrayDiscAnchor(const CdTrayConfig& config, const Opening& opening) {
    const CdTrayDimensions d = cdTrayDimensions(config, opening);
    const float floor = config.plateTop - std::min(config.wellDepth, config.plateThickness - 2);
    return glm::translate(glm::mat4(1), {0.0f, floor, d.discCenterZ});
}

float cdTrayDiscSpin(const SequenceConfig& sequence, const CdTrayPose& pose) {
    const float remaining = 1.0f - easeCubicOut(std::clamp(pose.discLanding, 0.0f, 1.0f));
    return sequence.discTurns * 6.28318531f * remaining;
}

glm::mat4 cdTrayDiscModel(const CdTrayConfig& config, const SequenceConfig& sequence,
                          const Opening& opening, const CdTrayPose& pose) {
    const float remaining =
        1.0f - easeCubicInOut(std::clamp(pose.discLanding, 0.0f, 1.0f));
    // Descente verticale, dans le repère du tiroir
    glm::mat4 model = cdTrayNode(config, opening, pose) * cdTrayDiscAnchor(config, opening);
    model = glm::translate(model, {0.0f, sequence.discDropHeight * remaining, 0.0f});
    return glm::rotate(model, cdTrayDiscSpin(sequence, pose), {0.0f, 1.0f, 0.0f});
}

} // namespace cdp3d
