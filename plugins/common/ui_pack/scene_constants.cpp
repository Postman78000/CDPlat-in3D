#include "plugins/common/ui_pack/scene_constants.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

namespace cdp3d {

namespace {

void readSceneConstants(const nlohmann::json& doc, SceneConstants& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/scene.json", "", errors);
    f.num("profondeur_lcd", out.lcdDepth, 0, 100);
    f.num("profondeur_pochette", out.coverDepth, 0, 100);
    f.num("profondeur_tiroir", out.drawerDepth, 0, 100);
    f.num("popup_z", out.popupZ, 0, 300);
    f.num("popup_epaisseur", out.popupDepth, 0, 100);
    f.num("popup_hauteur_touche", out.popupKeyHeight, 0, 100);
    f.num("curseur_z", out.sliderZ, 0, 100);
    f.num("tuile_brossage", out.brushTile, 1, 4096);
    f.num("cadence_defilement_ms", out.tickMs, 1, 1000);
    f.num("delai_anneau_ms", out.ringDelayMs, 0, 5000);
    f.num("relevement_gorge", out.trayLift, 0, 10);
}

} // namespace

const SceneConstants& sceneConstants() {
    return cdpack::cachedStyle<SceneConstants>("commun/scene.json", &readSceneConstants);
}

} // namespace cdp3d
