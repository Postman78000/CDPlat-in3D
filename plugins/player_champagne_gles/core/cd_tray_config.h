#pragma once

// Réglages du tiroir CD (section scene3d.tray de ressources.json).
// Longueurs en unités de la mise en page (1024x600), sauf mention contraire.
// La face avant prend les dimensions de l'ouverture de la façade
// (scene3d.facade.drawer) : elles ne se règlent pas ici.

namespace cdp3d {

struct CdTrayConfig {
    bool enabled{true};        // false : ancien volet fixe, sans séquence

    // Disque audio (cotes réelles, en mm). L'échelle de la scène s'en déduit :
    // la partie interne contient le logement et un bord de rimMm de chaque côté
    float discMm{120.0f};
    float discThicknessMm{1.0f};
    float holeMm{15.0f};
    float smallDiscMm{80.0f};
    float discClearanceMm{0.4f};   // jeu : sans lui, disque et paroi se confondent
    bool smallWell{true};          // logement central des CD de 80 mm

    // Chariot
    float plateWidthRatio{0.95f};  // partie interne / largeur de l'ouverture
    float rimMm{1.5f};             // bord autour du logement, sur les quatre côtés
    float plateTop{50.0f};     // dessus du plateau, au-dessus du milieu de la face avant
    float plateThickness{24.0f};
    float wellDepth{9.0f};
    float smallWellDepth{5.0f};
    int segments{64};          // cercles des logements

    // Face avant
    float faceThickness{7.0f};
    float faceBevel{1.0f};     // 0 : aucun joint visible, tiroir fermé

    // Course : le tiroir coulisse à l'horizontale, le long de l'axe z du lecteur
    float travel{0.0f};        // 0 : calculée pour dégager entièrement le plateau
    float travelMargin{8.0f};
};

} // namespace cdp3d
