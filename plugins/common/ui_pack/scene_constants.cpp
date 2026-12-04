#include "plugins/common/ui_pack/scene_constants.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

#include <cstdio>
#include <map>
#include <string>

namespace cdp3d {

namespace {

struct Palette {
    std::map<std::string, SceneColor> colors;
};

void readPalette(const nlohmann::json& doc, Palette& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/scene.json", "", errors);
    const cdpack::Fields list = f.child("couleurs");
    for (auto it = list.json().begin(); it != list.json().end(); ++it) {
        float rgb[3] = {};
        const nlohmann::json holder{{"v", it.value()}};
        const cdpack::Fields one(holder, "commun/scene.json", "/couleurs/" + it.key(), errors);
        if (one.numbers("v", rgb, 3)) {
            out.colors[it.key()] = {rgb[0], rgb[1], rgb[2]};
        }
    }
}

void readSceneConstants(const nlohmann::json& doc, SceneConstants& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/scene.json", "", errors);
    f.num("profondeur_lcd", out.lcdDepth, 0, 100);
    f.num("profondeur_pochette", out.coverDepth, 0, 100);
    f.num("profondeur_tiroir", out.drawerDepth, 0, 100);
    f.num("popup_z", out.popupZ, 0, 300);
    f.num("popup_epaisseur", out.popupDepth, 0, 100);
    f.num("popup_hauteur_touche", out.popupKeyHeight, 0, 100);
    f.num("curseur_z", out.sliderZ, 0, 100);
    f.num("cadence_defilement_ms", out.tickMs, 1, 1000);
    f.num("delai_anneau_ms", out.ringDelayMs, 0, 5000);
    f.num("relevement_gorge", out.trayLift, 0, 10);
}

} // namespace

SceneColor sceneColor(const char* name) {
    const Palette& palette = cdpack::cachedStyle<Palette>("commun/scene.json", &readPalette);
    const auto it = palette.colors.find(name);
    if (it == palette.colors.end()) {
        std::fprintf(stderr, "[interface] commun/scene.json : /couleurs/%s absente\n", name);
        return {};
    }
    return it->second;
}

const SceneConstants& sceneConstants() {
    return cdpack::cachedStyle<SceneConstants>("commun/scene.json", &readSceneConstants);
}

} // namespace cdp3d
