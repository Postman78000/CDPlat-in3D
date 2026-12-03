#pragma once

// Blocs d'une scène compacte (cahier « Format compact et mode pile », §7 et §8) : les commandes
// d'un côté, les afficheurs de l'autre. Partagé par les trois appareils

namespace cdp3d {

enum class Block { None, Controls, Displays };

// Étendue horizontale [x, x + largeur] d'un bloc, écrite pour les commandes à gauche. Largeur
// nulle : scène sans blocs, rien à échanger
struct BlockSpan {
    float x{0};
    float width{0};
};

// Échange des deux blocs pour un utilisateur gaucher : le bloc de gauche prend la place du bloc de
// droite, aligné sur son bord extérieur, et réciproquement. Appliqué deux fois, l'échange redonne
// la mise en page d'origine
struct BlockSwap {
    float controlsShift{0};   // à ajouter à l'abscisse de chaque élément du bloc commandes
    float displaysShift{0};   // idem pour le bloc afficheurs
    BlockSpan controls;       // nouvelles étendues
    BlockSpan displays;
    bool valid{false};
};

inline BlockSwap planBlockSwap(const BlockSpan& controls, const BlockSpan& displays) {
    BlockSwap swap;
    if (controls.width <= 0 || displays.width <= 0) {
        return swap;
    }
    const bool controlsLeft = controls.x <= displays.x;
    const float newControlsX =
        controlsLeft ? displays.x + displays.width - controls.width : displays.x;
    const float newDisplaysX =
        controlsLeft ? controls.x : controls.x + controls.width - displays.width;
    swap.controlsShift = newControlsX - controls.x;
    swap.displaysShift = newDisplaysX - displays.x;
    swap.controls = {newControlsX, controls.width};
    swap.displays = {newDisplaysX, displays.width};
    swap.valid = true;
    return swap;
}

} // namespace cdp3d
