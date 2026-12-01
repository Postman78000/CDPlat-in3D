#include "geometry.h"

#include <mapbox/earcut.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace cdp3d {

namespace {

constexpr float kPi = 3.14159265358979f;

uint16_t addVertex(MeshData& mesh, const glm::vec3& position, const glm::vec3& normal,
                   const glm::vec2& uv) {
    if (mesh.vertices.size() >= 65535) {
        throw std::length_error("maillage trop grand pour des index 16 bits");
    }
    mesh.vertices.push_back({position, normal, uv});
    return static_cast<uint16_t>(mesh.vertices.size() - 1);
}

void addTriangle(MeshData& mesh, uint16_t a, uint16_t b, uint16_t c) {
    mesh.indices.insert(mesh.indices.end(), {a, b, c});
}

// uv de la façade : coordonnées de la mise en page ramenées à 0..1
glm::vec2 layoutUv(glm::vec2 world) {
    return {world.x / kSceneWidth, 1.0f - world.y / kSceneHeight};
}

// Normale 2D sortante au point i d'un contour tournant dans le sens direct
glm::vec2 outwardNormal(const Outline& outline, size_t i) {
    const size_t n = outline.size();
    glm::vec2 sum(0.0f);
    for (const size_t edge : {(i + n - 1) % n, i}) {
        const glm::vec2 d = outline[(edge + 1) % n] - outline[edge];
        const float length = glm::length(d);
        if (length > 1e-5f) {
            sum += glm::vec2(d.y, -d.x) / length;
        }
    }
    const float length = glm::length(sum);
    return length > 1e-5f ? sum / length : glm::vec2(1.0f, 0.0f);
}

} // namespace

void MeshData::append(const MeshData& other) {
    if (vertices.size() + other.vertices.size() > 65535) {
        throw std::length_error("maillage trop grand pour des index 16 bits");
    }
    const uint16_t base = static_cast<uint16_t>(vertices.size());
    vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
    for (const uint16_t index : other.indices) {
        indices.push_back(static_cast<uint16_t>(base + index));
    }
}

Outline roundedRect(float width, float height, float radius, int segments) {
    radius = std::clamp(radius, 0.01f, std::min(width, height) / 2 - 0.01f);
    segments = std::max(1, segments);
    Outline out;
    // Un quart de cercle par coin, en partant du coin haut droit
    const glm::vec2 centers[4] = {{width / 2 - radius, height / 2 - radius},
                                  {-width / 2 + radius, height / 2 - radius},
                                  {-width / 2 + radius, -height / 2 + radius},
                                  {width / 2 - radius, -height / 2 + radius}};
    for (int corner = 0; corner < 4; ++corner) {
        for (int i = 0; i <= segments; ++i) {
            const float angle =
                (static_cast<float>(corner) + static_cast<float>(i) / segments) * kPi / 2;
            out.push_back(centers[corner] + radius * glm::vec2(std::cos(angle), std::sin(angle)));
        }
    }
    return out;
}

Outline circle(float radius, int segments) {
    Outline out;
    for (int i = 0; i < segments; ++i) {
        const float angle = 2 * kPi * static_cast<float>(i) / segments;
        out.push_back(radius * glm::vec2(std::cos(angle), std::sin(angle)));
    }
    return out;
}

Outline translated(const Outline& outline, glm::vec2 offset) {
    Outline out = outline;
    for (glm::vec2& p : out) {
        p += offset;
    }
    return out;
}

void addBand(MeshData& mesh, const Outline& from, float zFrom, const Outline& to, float zTo,
             bool outward, bool smoothProfile) {
    if (from.size() != to.size() || from.size() < 3) {
        throw std::invalid_argument("contours incompatibles");
    }
    const size_t n = from.size();
    // Inclinaison du profil, mesurée sur le premier point
    const float run = glm::length(to[0] - from[0]);
    const float rise = zTo - zFrom;
    float flat = std::abs(rise);
    float up = run;
    const float length = std::sqrt(flat * flat + up * up);
    flat = length > 1e-5f ? flat / length : 1.0f;
    up = length > 1e-5f ? up / length : 0.0f;
    if (!smoothProfile) {
        flat = 1.0f;
        up = 0.0f;
    }

    const uint16_t base = static_cast<uint16_t>(mesh.vertices.size());
    for (size_t i = 0; i < n; ++i) {
        const glm::vec2 side = outwardNormal(from, i) * (outward ? 1.0f : -1.0f);
        const glm::vec3 normal = glm::normalize(glm::vec3(side * flat, up));
        addVertex(mesh, glm::vec3(from[i], zFrom), normal, layoutUv(from[i]));
        addVertex(mesh, glm::vec3(to[i], zTo), normal, layoutUv(to[i]));
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        const uint16_t a = static_cast<uint16_t>(base + 2 * i);
        const uint16_t b = static_cast<uint16_t>(base + 2 * j);
        // Orientation choisie d'après la normale voulue : indépendante du sens
        // dans lequel le profil monte ou descend
        const auto emit = [&mesh](uint16_t p, uint16_t q, uint16_t r) {
            const Vertex& va = mesh.vertices[p];
            const Vertex& vb = mesh.vertices[q];
            const Vertex& vc = mesh.vertices[r];
            const glm::vec3 face = glm::cross(vb.position - va.position, vc.position - va.position);
            if (glm::dot(face, face) < 1e-8f) {
                return;
            }
            if (glm::dot(face, va.normal + vb.normal + vc.normal) >= 0) {
                addTriangle(mesh, p, q, r);
            } else {
                addTriangle(mesh, p, r, q);
            }
        };
        emit(a, b, static_cast<uint16_t>(b + 1));
        emit(a, static_cast<uint16_t>(b + 1), static_cast<uint16_t>(a + 1));
    }
}

void addFlat(MeshData& mesh, const Outline& outer, const std::vector<Outline>& holes, float z) {
    using EarPoint = std::array<float, 2>;
    std::vector<std::vector<EarPoint>> polygon;
    std::vector<glm::vec2> points;
    const auto addRing = [&](const Outline& ring) {
        std::vector<EarPoint> converted;
        for (const glm::vec2& p : ring) {
            converted.push_back({p.x, p.y});
            points.push_back(p);
        }
        polygon.push_back(std::move(converted));
    };
    addRing(outer);
    for (const Outline& hole : holes) {
        addRing(hole);
    }
    const std::vector<uint16_t> triangles = mapbox::earcut<uint16_t>(polygon);

    const uint16_t base = static_cast<uint16_t>(mesh.vertices.size());
    for (const glm::vec2& p : points) {
        addVertex(mesh, glm::vec3(p, z), {0, 0, 1}, layoutUv(p));
    }
    for (size_t i = 0; i + 2 < triangles.size(); i += 3) {
        const glm::vec2 a = points[triangles[i]];
        const glm::vec2 b = points[triangles[i + 1]];
        const glm::vec2 c = points[triangles[i + 2]];
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (std::abs(area) < 1e-5f) {
            continue;
        }
        const uint16_t i0 = static_cast<uint16_t>(base + triangles[i]);
        const uint16_t i1 = static_cast<uint16_t>(base + triangles[i + 1]);
        const uint16_t i2 = static_cast<uint16_t>(base + triangles[i + 2]);
        addTriangle(mesh, i0, area > 0 ? i1 : i2, area > 0 ? i2 : i1);
    }
}

MeshData extrudedPlate(float width, float height, float radius, float bevel, float top,
                       float bottom, int segments) {
    MeshData mesh;
    bevel = std::max(0.0f, std::min({bevel, std::min(width, height) / 4, top - bottom}));
    const Outline outer = roundedRect(width, height, radius, segments);
    const Outline front = roundedRect(width - 2 * bevel, height - 2 * bevel,
                                      std::max(0.5f, radius - bevel), segments);
    addFlat(mesh, front, {}, top);
    for (Vertex& v : mesh.vertices) {
        v.uv = {v.position.x / width + 0.5f, 0.5f - v.position.y / height};
    }
    const size_t frontCount = mesh.vertices.size();
    if (bevel > 0) {
        addBand(mesh, outer, top - bevel, front, top, true);
    }
    addBand(mesh, outer, bottom, outer, top - bevel, true);
    for (size_t i = frontCount; i < mesh.vertices.size(); ++i) {
        Vertex& v = mesh.vertices[i];
        v.uv = {v.position.x / width + 0.5f, 0.5f - v.position.y / height};
    }
    return mesh;
}

MeshData quad(float width, float height) {
    MeshData mesh;
    const float x = width / 2;
    const float y = height / 2;
    addVertex(mesh, {-x, -y, 0}, {0, 0, 1}, {0, 1});
    addVertex(mesh, {x, -y, 0}, {0, 0, 1}, {1, 1});
    addVertex(mesh, {x, y, 0}, {0, 0, 1}, {1, 0});
    addVertex(mesh, {-x, y, 0}, {0, 0, 1}, {0, 0});
    addTriangle(mesh, 0, 1, 2);
    addTriangle(mesh, 0, 2, 3);
    return mesh;
}

MeshData disc(float radius, float z, int segments) {
    MeshData mesh;
    addFlat(mesh, circle(radius, segments), {}, z);
    return mesh;
}

FacadeMeshes buildFacade(const SceneLayout& layout, const Scene3dConfig& config, int segments) {
    FacadeMeshes out;
    const FacadeConfig& shape = config.facadeShape;
    const ButtonShape& button = config.buttonShape;

    const auto opening = [](const Rect& r, float radius, float depth, float chamfer) {
        return Opening{{r.cx(), kSceneHeight - r.cy()}, r.w, r.h, radius, depth, chamfer};
    };

    // Cuvettes des boutons : la mise en page définit l'ouverture
    for (const ButtonLayout& item : layout.buttons) {
        out.openings.push_back(opening(item.rect, button.cornerRadius + 2, button.wellDepth, 2));
    }
    const size_t buttonOpenings = out.openings.size();
    out.openings.push_back(opening(layout.lcdFrame, 6, kLcdDepth, 0));
    out.openings.push_back(opening(layout.coverFrame, 6, kCoverDepth, 0));
    // Le tiroir est ignoré s'il recouvrirait une autre ouverture
    bool drawer = shape.drawer.w > 20 && shape.drawer.h > 20;
    for (const ButtonLayout& item : layout.buttons) {
        const Rect& a = item.rect;
        const Rect& b = shape.drawer;
        drawer = drawer && !(a.x < b.x + b.w + 4 && b.x < a.x + a.w + 4 && a.y < b.y + b.h + 4 &&
                             b.y < a.y + a.h + 4);
    }
    if (drawer) {
        out.openings.push_back(opening(shape.drawer, 8, kDrawerDepth, 3));
        out.hasDrawer = true;
    }

    // Plaque percée
    const glm::vec2 center(kSceneWidth / 2, kSceneHeight / 2);
    const Outline plate = translated(
        roundedRect(kSceneWidth, kSceneHeight, shape.cornerRadius, segments), center);
    const Outline plateFront = translated(
        roundedRect(kSceneWidth - 2 * shape.bevel, kSceneHeight - 2 * shape.bevel,
                    std::max(0.5f, shape.cornerRadius - shape.bevel), segments),
        center);
    std::vector<Outline> holes;
    for (const Opening& o : out.openings) {
        Outline hole = translated(roundedRect(o.width + 2 * o.chamfer, o.height + 2 * o.chamfer,
                                              o.radius + o.chamfer, segments),
                                  o.center);
        // earcut attend des trous de sens opposé au contour
        std::reverse(hole.begin(), hole.end());
        holes.push_back(std::move(hole));
    }
    addFlat(out.face, plateFront, holes, 0);
    if (shape.bevel > 0) {
        addBand(out.face, plate, -shape.bevel, plateFront, 0, true);
    }
    addBand(out.face, plate, -shape.thickness, plate, -shape.bevel, true);

    // Parois et fonds des ouvertures
    for (size_t i = 0; i < out.openings.size(); ++i) {
        const Opening& o = out.openings[i];
        const Outline rim = translated(roundedRect(o.width + 2 * o.chamfer,
                                                   o.height + 2 * o.chamfer,
                                                   o.radius + o.chamfer, segments),
                                       o.center);
        const Outline inner =
            translated(roundedRect(o.width, o.height, o.radius, segments), o.center);
        if (o.chamfer > 0) {
            addBand(out.face, rim, 0, inner, -o.chamfer, false);
        }
        addBand(out.face, inner, -o.chamfer, inner, -o.depth, false);
        const bool glassWindow = i == buttonOpenings || i == buttonOpenings + 1;
        if (!glassWindow) {
            addFlat(out.floors, inner, {}, -o.depth);
        } else {
            // Lèvre chromée de 3 autour de la fenêtre, légèrement en saillie
            const Outline mid = translated(
                roundedRect(o.width + 3, o.height + 3, o.radius + 1.5f, segments), o.center);
            const Outline outer = translated(
                roundedRect(o.width + 6, o.height + 6, o.radius + 3, segments), o.center);
            addBand(out.lips, outer, 0, mid, 1.6f, true);
            addBand(out.lips, inner, -0.5f, mid, 1.6f, false);
        }
    }

    if (shape.screws) {
        for (const glm::vec2& at : {glm::vec2(30, 574), glm::vec2(994, 574), glm::vec2(30, 35),
                                    glm::vec2(994, 35)}) {
            MeshData head;
            const Outline rim = translated(circle(11, 24), at);
            const Outline cap = translated(circle(9, 24), at);
            const Outline hex = translated(circle(4, 24), at);
            addBand(head, rim, 0.1f, cap, 2.5f, true);
            addFlat(head, cap, {Outline(hex.rbegin(), hex.rend())}, 2.5f);
            addBand(head, hex, 2.5f, translated(circle(3, 24), at), 0.2f, false);
            addFlat(head, translated(circle(3, 24), at), {}, 0.2f);
            out.screws.append(head);
        }
    }
    return out;
}

MeshData buildPlayerBody(const Scene3dConfig& config, float depth, int segments) {
    const FacadeConfig& shape = config.facadeShape;
    const Outline outline = translated(
        roundedRect(kSceneWidth, kSceneHeight, shape.cornerRadius, segments),
        {kSceneWidth / 2, kSceneHeight / 2});
    MeshData mesh;
    // Dessus, flancs et dessous : de l'arrière de la façade jusqu'au fond
    addBand(mesh, outline, -std::max(depth, shape.thickness + 1), outline, -shape.thickness,
            true);
    MeshData back;
    addFlat(back, outline, {}, -std::max(depth, shape.thickness + 1));
    for (Vertex& v : back.vertices) {
        v.normal = -v.normal;
    }
    for (size_t i = 0; i + 2 < back.indices.size(); i += 3) {
        std::swap(back.indices[i + 1], back.indices[i + 2]);
    }
    mesh.append(back);
    return mesh;
}

MeshData equalizerMesh(const SceneLayout& layout) {
    // Mêmes proportions que l'interface 2D
    const int columns = layout.equalizerColumns;
    const int rows = layout.equalizerRows;
    const Rect& area = layout.equalizer;
    const float columnGap = 6;
    const float barGap = 2;
    const float baseWidth = std::floor((area.w - columnGap * (columns - 1)) / columns);
    const float width = std::max(1.0f, std::floor(baseWidth * 0.95f));
    const float height = std::max(
        1.0f, std::floor(std::floor((area.h - barGap * (rows - 1)) / rows) * 1.02f));

    MeshData mesh;
    for (int c = 0; c < columns; ++c) {
        for (int r = 0; r < rows; ++r) {
            const float left = area.x + c * (width + columnGap);
            const float top = area.y + area.h - (r + 1) * (height + barGap) + barGap;
            const float y0 = kSceneHeight - top - height;
            const glm::vec2 id(static_cast<float>(c), static_cast<float>(r));
            const uint16_t a = addVertex(mesh, {left, y0, 0}, {0, 0, 1}, id);
            const uint16_t b = addVertex(mesh, {left + width, y0, 0}, {0, 0, 1}, id);
            const uint16_t d = addVertex(mesh, {left + width, y0 + height, 0}, {0, 0, 1}, id);
            const uint16_t e = addVertex(mesh, {left, y0 + height, 0}, {0, 0, 1}, id);
            addTriangle(mesh, a, b, d);
            addTriangle(mesh, a, d, e);
        }
    }
    return mesh;
}

} // namespace cdp3d
