#pragma once

// Apparence de la scène du tuner : appareils/tuner/scene.json (jalon J4, EF-SCN-01, EF-SCN-03).
// Une valeur par appareil, reprise telle quelle des anciennes constantes (EF-SCN-05).

namespace radio3d {

struct RadioSceneStyle {
    float thickness{};        // épaisseur de la façade
    float corner{};           // rayon des angles
    float lcdDepth{};
    float logoDepth{};
    float vuDepth{};
    float keyHeight{};
    float memoryHeight{};
    float plaqueHeight{};
    float travel{};           // course d'une touche
    double logoFadeMs{};
    double scrollPauseMs{};
    float scrollSpeed{};      // unités par seconde
    float equalizerFall{};    // segments par seconde
    float knobStartDeg{};     // rotation de la molette avant effet
    float volumeSweepDeg{};   // débattement du volume
    float lineHeight{};       // ligne du popup, pour le glisser de la liste
};

// Lu une fois dans le pack (service partagé)
const RadioSceneStyle& radioStyle();

} // namespace radio3d
