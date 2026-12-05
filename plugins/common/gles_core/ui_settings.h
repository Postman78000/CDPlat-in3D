#pragma once

// Réglages d'apparence communs, lus dans le pack d'interface (jalon J4) : commun/camera.json,
// commun/sequences.json, commun/pile.json, commun/qualite.json. Plus aucune valeur par défaut
// dans le code (EF-JSON-06) : un champ absent ou hors plage est une erreur détaillée.

#include "camera_config.h"
#include "finish.h"
#include "quality.h"
#include "sequence_config.h"

#include <string>
#include <vector>

#include "plugins/common/ui_pack/scene_constants.h"

namespace cdp3d {

// Pile d'appareils compacts (EF-PILE-01) et pieds de chaque appareil
struct PileSettings {
    float margin{};        // marge basse et haute de la pile
    float footHeight{};
    float pauseMs{};       // pause entre le recul et le retour de la pile
    float footWidth{};
    float footInset{};     // retrait du pied depuis le bord latéral
    float footLength{};    // profondeur d'un pied
    float footSetback{};   // retrait par rapport à l'avant et à l'arrière
    float footCorner{};
    float footBevel{};
    float footColor[3]{};   // composantes 0..1
};

// Effets visuels d'un niveau de qualité (EF-DIV-03)
struct QualitySettings {
    bool halo{};             // lueur des voyants et des boutons ronds
    bool details{};          // libellés secondaires, reflets, liseré du curseur
    int cornerSegments{};    // segments d'un arrondi de façade
    int plateSegments{};     // segments d'un arrondi de plaque (lecteur de CD)
    int occlusionSize{};     // largeur de la carte d'occlusion
    int finishSize{};        // taille maximale des textures de finition
    bool finishNormals{};    // carte de normales de la finition
    int teeth{};             // dents de la molette du tuner
};

// Réglages communs, chargés une fois. En cas d'erreur, les valeurs sont nulles et `settingsErrors()`
// les détaille (le pack est vérifié à l'ouverture par l'hôte : cela ne doit pas arriver)
const CameraConfig& packCamera();
const SequenceConfig& packSequence();
const PileSettings& pileSettings();
const QualitySettings& qualitySettings(Quality quality);
std::vector<std::string> settingsErrors();
// Couleurs d'une finition (commun/finitions.json)
FinishStyle packFinishStyle(Finish finish);

// Hauteur de la pile de `count` appareils de format `appliance` (trois sur bureau ; deux sur Android,
// sans lecteur de CD)
inline SceneFormat pileFormat(SceneFormat appliance, int count = kPileCount) {
    const PileSettings& pile = pileSettings();
    return {appliance.width, 2 * pile.margin + static_cast<float>(count) * (appliance.height + pile.footHeight)};
}
// Hauteur d'un appareil de la pile qui remplit une scène de hauteur `sceneHeight`
inline float pileApplianceHeight(float sceneHeight, int count = kPileCount) {
    const PileSettings& pile = pileSettings();
    return (sceneHeight - 2 * pile.margin) / static_cast<float>(count) - pile.footHeight;
}
// Hauteur monde du dessous de l'appareil `index` (0 : en bas, 2 : en haut)
inline float pileOffset(int index, SceneFormat appliance) {
    const PileSettings& pile = pileSettings();
    return pile.margin + pile.footHeight + static_cast<float>(index) * (appliance.height + pile.footHeight);
}
// Appareil dont la façade contient la hauteur monde `worldY`, ou -1
inline int pileIndexAt(float worldY, SceneFormat appliance, int count = kPileCount) {
    for (int i = 0; i < count; ++i) {
        const float bottom = pileOffset(i, appliance);
        if (worldY >= bottom && worldY < bottom + appliance.height) {
            return i;
        }
    }
    return -1;
}

} // namespace cdp3d
