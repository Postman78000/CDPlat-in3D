#pragma once

// Géométrie de la pile de trois appareils compacts (cahier « Format compact et mode pile »,
// EF-PILE-01 et EF-PILE-04). Repère monde : y vers le haut, y = 0 en bas de la pile

#include "types.h"

namespace cdp3d {

// Hauteur monde du dessous de l'appareil `index` (0 : en bas, 2 : en haut) : marge basse, puis le
// pied de chaque appareil et les appareils plus bas
constexpr float pileOffset(int index, SceneFormat appliance) {
    return kPileMargin + kFootHeight + static_cast<float>(index) * (appliance.height + kFootHeight);
}

// Appareil dont la façade contient la hauteur monde `worldY`, ou -1 : un pied, un jeu entre
// appareils ou une marge n'ont pas de destinataire
constexpr int pileIndexAt(float worldY, SceneFormat appliance) {
    for (int i = 0; i < kPileCount; ++i) {
        const float bottom = pileOffset(i, appliance);
        if (worldY >= bottom && worldY < bottom + appliance.height) {
            return i;
        }
    }
    return -1;
}

static_assert(pileOffset(kPileCount - 1, kCompactFormat) + kCompactFormat.height + kPileMargin ==
                  pileFormat(kCompactFormat).height,
              "la pile ne remplit pas exactement sa hauteur");

} // namespace cdp3d
