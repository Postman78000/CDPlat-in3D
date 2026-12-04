#include "plugins/common/gles_core/ui_settings.h"
#include "facade.h"

#include <algorithm>

namespace cdp3d {

FacadeMeshes buildFacade(const SceneLayout& layout, const Scene3dConfig& config, int segments) {
    FacadeMeshes out;
    const FacadeConfig& shape = config.facadeShape;
    const ButtonShape& button = config.buttonShape;

    const SceneFormat format = config.format;
    const auto opening = [&format](const Rect& r, float radius, float depth, float chamfer) {
        return Opening{{r.cx(), format.height - r.cy()}, r.w, r.h, radius, depth, chamfer};
    };

    // Cuvettes des boutons : la mise en page définit l'ouverture
    for (const ButtonLayout& item : layout.buttons) {
        if (button.wellDepth <= 0) {
            continue;   // boutons posés sur la façade, sans cuvette (comme le lecteur USB et le tuner)
        }
        out.openings.push_back(opening(item.rect, item.round ? item.rect.w / 2 : button.cornerRadius + 2,
                                       button.wellDepth, 2));
    }
    const size_t buttonOpenings = out.openings.size();
    out.openings.push_back(opening(layout.lcdFrame, 6, cdp3d::sceneConstants().lcdDepth, 0));
    out.openings.push_back(opening(layout.coverFrame, 6, cdp3d::sceneConstants().coverDepth, 0));
    // Le tiroir est ignoré s'il recouvrirait une autre ouverture
    bool drawer = shape.drawer.w > 20 && shape.drawer.h > 20;
    for (const ButtonLayout& item : layout.buttons) {
        const Rect& a = item.rect;
        const Rect& b = shape.drawer;
        drawer = drawer && !(a.x < b.x + b.w + 4 && b.x < a.x + a.w + 4 && a.y < b.y + b.h + 4 &&
                             b.y < a.y + a.h + 4);
    }
    if (drawer) {
        out.openings.push_back(opening(shape.drawer, 8, cdp3d::sceneConstants().drawerDepth, 3));
        out.hasDrawer = true;
    }

    // Plaque percée
    const glm::vec2 center(format.width / 2, format.height / 2);
    const Outline plate = translated(
        roundedRect(format.width, format.height, shape.cornerRadius, segments), center);
    const Outline plateFront = translated(
        roundedRect(format.width - 2 * shape.bevel, format.height - 2 * shape.bevel,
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
        // Aux coins : 30 des bords latéraux, 26 du haut et 35 du bas (574 et 35 en 1024 x 600)
        const float right = format.width - 30;
        const float top = format.height - 26;
        for (const glm::vec2& at : {glm::vec2(30, top), glm::vec2(right, top), glm::vec2(30, 35),
                                    glm::vec2(right, 35)}) {
            out.screws.append(screwHead(at));
        }
    }
    return out;
}

} // namespace cdp3d
