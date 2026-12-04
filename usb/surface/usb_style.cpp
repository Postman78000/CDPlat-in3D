#include "usb_style.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

namespace usbsurf {

namespace {

void read(const nlohmann::json& doc, UsbSceneStyle& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "appareils/usb/scene.json", "", errors);
    f.num("epaisseur", out.thickness, 4, 60);
    f.num("coin", out.corner, 0, 60);
    f.num("profondeur_lcd", out.lcdDepth, 0, 60);
    f.num("profondeur_pochette", out.coverDepth, 0, 60);
    f.num("hauteur_touche", out.keyHeight, 1, 60);
    f.num("hauteur_touche_mode", out.modeHeight, 1, 60);
    f.num("course", out.travel, 0, 60);
    f.num("hauteur_plaque", out.plateHeight, 0, 60);
    f.num("hauteur_curseur", out.sliderHeight, 0, 60);
    f.num("hauteur_muet", out.muteHeight, 0, 60);
    float value = 0;
    if (f.num("pause_defilement_ms", value, 0, 20000)) {
        out.scrollPauseMs = value;
    }
    f.num("vitesse_defilement", out.scrollSpeed, 1, 1000);
    f.num("chute_spectre", out.spectrumFall, 1, 1000);
    if (f.num("clignotement_voyant_ms", value, 0, 5000)) {
        out.blinkLedMs = value;
    }
    if (f.num("fondu_pochette_ms", value, 0, 5000)) {
        out.coverFadeMs = value;
    }
}

} // namespace

const UsbSceneStyle& usbStyle() {
    return cdpack::cachedStyle<UsbSceneStyle>("appareils/usb/scene.json", &read);
}

} // namespace usbsurf
