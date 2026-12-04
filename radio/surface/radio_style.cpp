#include "radio_style.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

namespace radio3d {

namespace {

void read(const nlohmann::json& doc, RadioSceneStyle& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "appareils/tuner/scene.json", "", errors);
    f.num("epaisseur", out.thickness, 4, 60);
    f.num("coin", out.corner, 0, 60);
    f.num("profondeur_lcd", out.lcdDepth, 0, 60);
    f.num("profondeur_logo", out.logoDepth, 0, 60);
    f.num("profondeur_vu", out.vuDepth, 0, 60);
    f.num("hauteur_touche", out.keyHeight, 1, 60);
    f.num("hauteur_memoire", out.memoryHeight, 1, 60);
    f.num("hauteur_plaque", out.plaqueHeight, 0, 60);
    f.num("course", out.travel, 0, 60);
    float value = 0;
    if (f.num("fondu_logo_ms", value, 0, 10000)) {
        out.logoFadeMs = value;
    }
    if (f.num("pause_defilement_ms", value, 0, 20000)) {
        out.scrollPauseMs = value;
    }
    f.num("vitesse_defilement", out.scrollSpeed, 1, 1000);
    f.num("chute_spectre", out.equalizerFall, 1, 1000);
    f.num("molette_depart_deg", out.knobStartDeg, 0, 90);
    f.num("volume_debattement_deg", out.volumeSweepDeg, 10, 720);
    f.num("hauteur_ligne_popup", out.lineHeight, 1, 200);
}

} // namespace

const RadioSceneStyle& radioStyle() {
    return cdpack::cachedStyle<RadioSceneStyle>("appareils/tuner/scene.json", &read);
}

} // namespace radio3d
