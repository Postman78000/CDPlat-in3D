#pragma once

// Réglages de la séquence jouée à la mise sous tension (section scene3d.sequence
// de ressources.json). Toutes les durées sont en millisecondes, les angles en
// degrés, les longueurs en unités de la mise en page (façade de 1024x600).

#include "types.h"

namespace cdp3d {

struct SequenceConfig {
    // Format de la façade (1024x600 sauf scène compacte). Sert au centre de rotation et aux points
    // à cadrer ; la profondeur du boîtier reste celle du format standard (EF-GEO-03)
    SceneFormat format{kStandardFormat};

    // Durées des phases, dans l'ordre. Chacune est adoucie (ease-in-out)
    float recoilMs{1000.0f};     // recul et rotation, simultanés
    float openMs{800.0f};        // le tiroir sort
    float discMs{800.0f};        // le CD descend dans son logement
    float closeMs{800.0f};       // le tiroir rentre avec le CD
    float returnMs{1000.0f};     // retour face à l'utilisateur

    // Attente maximale, tiroir ouvert, de la pochette à imprimer sur le CD ;
    // passé ce délai, le disque arrive sans impression
    float coverWaitMs{3000.0f};

    // Orientation en fin de recul : rotation Y puis rotation X (model = T*Rx*Ry),
    // autour du centre du boîtier
    float yawDeg{-45.0f};        // sens horaire vu de dessus
    float pitchDeg{30.0f};       // le dessus bascule vers l'utilisateur

    // Boîtier
    float depthRatio{0.8f};      // profondeur / largeur de la façade
    Rgb bodyColor{Rgb::bytes(128, 132, 138)};   // gris métallique
    float bodyRoughness{0.45f};  // éclat spéculaire léger

    // Cadrage : part de la fenêtre laissée libre autour du lecteur
    float fitMargin{0.10f};

    // CD : hauteur de départ au-dessus de son logement et tours effectués
    float discDropHeight{1200.0f};
    float discTurns{1.0f};
};

} // namespace cdp3d
