#pragma once

// Réglages de la séquence jouée à la mise sous tension (commun/sequences.json ; section scene3d.sequence
// d'une mise en page, pour la surcharger). Toutes les durées sont en millisecondes, les angles en
// degrés, les longueurs en unités de la mise en page (façade de 1024x600).

#include "types.h"

namespace cdp3d {

struct SequenceConfig {
    // Format de la façade (1024x600 sauf scène compacte). Sert au centre de rotation et aux points
    // à cadrer ; la profondeur du boîtier reste celle du format standard (EF-GEO-03), sauf sur
    // l'écran d'un téléphone (phoneBody)
    SceneFormat format{kStandardFormat};

    // Durées des phases, dans l'ordre. Chacune est adoucie (ease-in-out)
    float recoilMs{};     // recul et rotation, simultanés
    float openMs{};        // le tiroir sort
    float discMs{};        // le CD descend dans son logement
    float closeMs{};       // le tiroir rentre avec le CD
    float returnMs{};     // retour face à l'utilisateur

    // Attente maximale, tiroir ouvert, de la pochette à imprimer sur le CD ;
    // passé ce délai, le disque arrive sans impression
    float coverWaitMs{};

    // Orientation en fin de recul : rotation Y puis rotation X (model = T*Rx*Ry),
    // autour du centre du boîtier
    float yawDeg{};        // sens horaire vu de dessus
    float pitchDeg{};       // le dessus bascule vers l'utilisateur

    // Boîtier
    float depthRatio{};      // profondeur / largeur de la façade
    float phoneDepthRatio{}; // écran Android : épaisseur / grand côté de la façade
    Rgb bodyColor{};             // gris métallique
    float bodyRoughness{};  // éclat spéculaire léger

    // Cadrage : part de la fenêtre laissée libre autour du lecteur
    float fitMargin{};

    // CD : hauteur de départ au-dessus de son logement et tours effectués
    float discDropHeight{};
    float discTurns{};
};

} // namespace cdp3d
