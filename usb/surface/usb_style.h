#pragma once

// Apparence de la scène du lecteur USB : appareils/usb/scene.json (jalon J4, EF-SCN-01, EF-SCN-06).
// Les hauteurs de dessin et de pointage viennent des mêmes champs.

#include <cstdint>

namespace usbsurf {

// Carrousel des pochettes (issue #25) : pose, glissement, couleurs, communs à la 3D et à la 2D
struct UsbCarouselStyle {
    float sideAngle{};        // rotation des pochettes latérales, en degrés
    float firstGap{};         // centre de la première voisine, en côtés de la centrale
    float nextGap{};          // écart entre deux voisines suivantes
    float shrink{};           // réduction de chaque rang
    float darken{};           // assombrissement de chaque rang
    double slideMs{};         // glissement d'une position à la suivante
    double inertiaMs{};       // lancer : la vitesse au relâchement porte encore ce temps
    int inertiaMax{};         // lancer : albums ajoutés au plus
    float depth{};            // hauteur des pochettes au-dessus de la façade (dessin et contacts)
    float panelDepth{};       // hauteur du fond sombre
    float sideByHeight{};     // côté de la pochette centrale, en part de la hauteur de la fenêtre
    float sideByWidth{};      // ... et en part de sa largeur (le plus petit des deux)
    float centerY{};          // hauteur du centre de la pochette, en part de la hauteur de la fenêtre
    float buttonMin{};        // côté minimal des flèches
    float buttonShare{};      // côté des flèches, en part du plus petit côté de la fenêtre
    float buttonMargin{};     // distance des flèches au bord, en part de la largeur
    float cameraDistance{};   // caméra virtuelle : distance au plan de la façade
    float reflection{};       // opacité des reflets
    uint8_t backTop[3]{};
    uint8_t backBottom[3]{};
    uint8_t button[3]{};
    float buttonOpacity{};
    uint8_t arrow[3]{};
    uint8_t arrowOff[3]{};
    uint8_t caption[3]{};
    uint8_t place[3]{};
    uint8_t play[3]{};            // icône de lecture sur la pochette centrale
    uint8_t playBack[3]{};
    float playBackOpacity{};
};

struct UsbSceneStyle {
    float thickness{};
    float corner{};
    float lcdDepth{};
    float coverDepth{};
    float keyHeight{};        // touche (dessin et pointage)
    float modeHeight{};       // touche de mode (dessin et pointage)
    float travel{};
    float plateHeight{};
    float sliderHeight{};     // pointage du curseur de volume
    float muteHeight{};       // pointage de la touche muet
    double scrollPauseMs{};
    float scrollSpeed{};
    float spectrumFall{};
    double blinkLedMs{};
    double coverFadeMs{};
    UsbCarouselStyle carousel;
};

const UsbSceneStyle& usbStyle();

} // namespace usbsurf
