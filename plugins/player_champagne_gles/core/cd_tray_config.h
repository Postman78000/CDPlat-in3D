#pragma once

// Réglages du tiroir CD (section tray de appareils/cd/scene.json).
// Longueurs en unités de la mise en page (1024x600), sauf mention contraire.
// La face avant se déduit de l'ouverture de la façade (scene3d.facade.drawer),
// au jeu faceGap près : ses dimensions ne se règlent pas ici.

namespace cdp3d {

struct CdTrayConfig {
    bool enabled{};        // false : ancien volet fixe, sans séquence

    // Disque audio (cotes réelles, en mm). L'échelle de la scène s'en déduit :
    // la partie interne contient le logement et un bord de rimMm de chaque côté
    float discMm{};
    float discThicknessMm{};
    float holeMm{};
    float smallDiscMm{};
    float discClearanceMm{};   // jeu : sans lui, disque et paroi se confondent
    bool smallWell{};          // logement central des CD de 80 mm
    // Fond du logement : trou de l'axe du moteur et fente du bloc laser, vers l'avant
    bool spindleHole{false};
    float spindleMm{};        // diamètre du trou de l'axe : celui du trou du CD audio (holeMm)
    float laserSlotMm{};       // largeur de la fente de la diode laser

    // Chariot
    float plateWidthRatio{};  // partie interne / largeur de l'ouverture
    float rimMm{};             // bord autour du logement, sur les quatre côtés
    float plateTop{};     // dessus du plateau, au-dessus du milieu de la face avant
    float plateThickness{};
    float wellDepth{};
    float smallWellDepth{};
    int segments{};          // cercles des logements

    // Face avant
    float faceThickness{};
    float faceBevel{};     // arête qui accroche la lumière
    // Jeu autour de la face, depuis le bord extérieur du chanfrein : il laisse
    // voir une rainure sombre qui dessine le tiroir fermé. 0 : face jointive
    // (avec faceBevel à 0, le tiroir devient invisible). Limité pour que la face
    // couvre encore le dessus du plateau
    float faceGap{};

    // Course : le tiroir coulisse à l'horizontale, le long de l'axe z du lecteur
    float travel{};        // 0 : calculée pour dégager entièrement le plateau
    float travelMargin{};
};

} // namespace cdp3d
