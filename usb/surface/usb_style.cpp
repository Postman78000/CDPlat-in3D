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
    const cdpack::Fields c = f.child("carrousel");
    UsbCarouselStyle& k = out.carousel;
    c.num("angle_lateral", k.sideAngle, 0, 89);
    c.num("ecart_premiere", k.firstGap, 0.1f, 2);
    c.num("ecart_suivantes", k.nextGap, 0.02f, 2);
    c.num("reduction", k.shrink, 0.3f, 1);
    c.num("assombrissement", k.darken, 0, 0.5f);
    if (c.num("glissement_ms", value, 0, 5000)) {
        k.slideMs = value;
    }
    if (c.num("inertie_ms", value, 0, 5000)) {
        k.inertiaMs = value;
    }
    c.integer("inertie_max", k.inertiaMax, 0, 50);
    c.num("hauteur", k.depth, 0, 1000);
    c.num("hauteur_fond", k.panelDepth, 0, 1000);
    c.num("cote_hauteur", k.sideByHeight, 0.1f, 1);
    c.num("cote_largeur", k.sideByWidth, 0.1f, 1);
    c.num("centre_vertical", k.centerY, 0.2f, 0.8f);
    c.num("bouton_min", k.buttonMin, 0, 500);
    c.num("bouton_part", k.buttonShare, 0.01f, 0.5f);
    c.num("bouton_marge", k.buttonMargin, 0, 0.3f);
    c.num("distance_camera", k.cameraDistance, 300, 20000);
    c.num("reflet", k.reflection, 0, 1);
    c.color("fond_haut", k.backTop);
    c.color("fond_bas", k.backBottom);
    c.color("bouton", k.button);
    c.num("opacite_bouton", k.buttonOpacity, 0, 1);
    c.color("fleche", k.arrow);
    c.color("fleche_inactive", k.arrowOff);
    c.color("legende", k.caption);
    c.color("place", k.place);
    c.color("lecture", k.play);
    c.color("fond_lecture", k.playBack);
    c.num("opacite_fond_lecture", k.playBackOpacity, 0, 1);
}

} // namespace

const UsbSceneStyle& usbStyle() {
    return cdpack::cachedStyle<UsbSceneStyle>("appareils/usb/scene.json", &read);
}

} // namespace usbsurf
