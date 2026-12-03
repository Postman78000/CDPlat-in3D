#pragma once

// Mise en page (sections existantes de ressources.json) et paramètres 3D
// (section facultative "scene3d", cahier des charges §6).

#include "cd_tray_config.h"
#include "gles_core/camera_config.h"
#include "gles_core/sequence_config.h"
#include "gles_core/types.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace cdp3d {

// Bloc d'un élément dans une mise en page compacte (cahier « Format compact et mode pile », §7)
enum class Block { None, Controls, Displays };

struct ButtonLayout {
    std::string name;
    Rect rect;
    int layer{1};
    Block block{Block::Controls};   // utile seulement si la scène définit des blocs
};

// Curseur de volume : zone touchable, rainure et poignée (mêmes cotes que le lecteur USB)
struct VolumeSliderLayout {
    Rect zone{926, 48, 56, 96};
    Rect groove{951, 58, 6, 76};
    float knobWidth{40};
    float knobHeight{16};
    bool present{false};
};

// Position verticale du centre de la poignée (100 en haut) et volume pour un déplacement
inline float volumeKnobCenterY(const VolumeSliderLayout& s, int volume) {
    return s.groove.y + s.groove.h * (1.0f - static_cast<float>(std::clamp(volume, 0, 100)) / 100.0f);
}
inline int volumeFromTravel(const VolumeSliderLayout& s, int startVolume, float deltaY) {
    const float change = -deltaY / std::max(1.0f, s.groove.h) * 100.0f;
    return std::clamp(static_cast<int>(std::lround(static_cast<float>(startVolume) + change)), 0, 100);
}

struct SceneLayout {
    VolumeSliderLayout slider;
    std::vector<ButtonLayout> buttons;   // boutons désactivés exclus

    Rect lcdFrame{324, 175, 677, 284};
    Rect lcdTop{324, 175, 677, 134};
    Point msg1{350, 185};
    Point msg2{350, 233};
    Rect lcdBottom{324, 309, 677, 150};
    Rect equalizer{361, 310, 640, 138};
    Rect coverFrame{26, 175, 283, 283};
    int equalizerColumns{14};
    int equalizerRows{12};
    bool equalizerStereo{false};

    Rect btPopup{200, 158, 624, 284};
    std::vector<Point> btLines;          // positions msgN_top_left
    float btZoom{1.0f};
    Rect irPopup{192, 90, 640, 420};

    const ButtonLayout* button(const std::string& name) const;
};

struct MaterialConfig {
    Rgb color;
    bool concentric{false};   // brossage : concentrique ou horizontal
    float brushStrength{0.6f};
    float roughness{0.35f};
};

struct ButtonStyle {
    std::string icon;
    Rgb ledOn;
    Rgb ledOff;
};

struct FacadeConfig {
    float thickness{18.0f};
    float cornerRadius{14.0f};
    float bevel{3.0f};
    Rect drawer{142, 49, 758, 104};   // tiroir CD ; largeur nulle = absent
    bool screws{true};
};

struct ButtonShape {
    float height{14.0f};
    float travel{8.0f};
    float cornerRadius{10.0f};
    float bevel{2.0f};
    float wellDepth{6.0f};
    float margin{3.0f};      // jeu entre le bouton et la zone de la mise en page
};

struct AnimationConfig {
    float pressMs{70};
    float releaseMs{160};
    float releaseOvershoot{0.08f};
    float ledMs{80};
    float ledDecayMs{250};
    float blinkMs{60};
    float longPressMs{3000};
    float popupOpenMs{180};
    float popupCloseMs{120};
    float powerOnMs{400};
    float eqSweepMs{300};
    float countdownMs{5000};
    float selectionMs{100};
    float coverMs{400};
    float coverFadeMs{200};
    float lcdFadeMs{120};
};

// Découpage horizontal d'une scène compacte, écrit pour les commandes à gauche : étendue
// [x, x + largeur] de chaque bloc. Vide (largeur nulle) : scène sans blocs, rien à échanger.
struct BlockSpan {
    float x{0};
    float width{0};
};

struct Scene3dConfig {
    // Dimensions de la scène : 1024 x 600 sauf section scene3d.format
    SceneFormat format{kStandardFormat};
    BlockSpan controlsSpan;
    BlockSpan displaysSpan;
    CameraConfig camera;
    std::string quality{"auto"};
    MaterialConfig facade{Rgb::bytes(214, 196, 160), false, 0.6f, 0.35f};
    MaterialConfig button{Rgb::bytes(198, 180, 145), true, 0.5f, 0.30f};
    Rgb lcdBackground = Rgb::bytes(4, 4, 4);
    FacadeConfig facadeShape;
    CdTrayConfig tray;
    SequenceConfig sequence;
    // Fixés par le plugin : finition choisie et dossier de ses textures (vide :
    // métal brossé calculé par le programme)
    Finish finish{Finish::Champagne};
    std::string textureDir;    // UTF-8
    float finishTile{1024.0f}; // unités couvertes par une répétition
    ButtonShape buttonShape;
    std::map<std::string, ButtonStyle> buttons;
    AnimationConfig animations;
    float equalizerDecayMs{0};

    // Style d'un bouton, avec les valeurs par défaut (icône du même nom)
    ButtonStyle style(const std::string& name) const;
};

// Main gauche : échange les deux blocs sans retourner leur contenu (§8). Le bloc de gauche prend
// la place du bloc de droite, aligné sur son bord extérieur, et réciproquement ; la position d'un
// élément à l'intérieur de son bloc ne change pas. Sans blocs, ne fait rien. Appliquée deux fois,
// redonne la mise en page d'origine.
void swapBlocks(SceneLayout& layout, Scene3dConfig& config);

// Lit les deux parties. false si le JSON ou la section scene3d est invalide ;
// `error` précise alors la cause. Un fichier sans scene3d est valide.
bool parseSceneResources(const std::string& jsonText, SceneLayout& layout, Scene3dConfig& config,
                         std::string& error);

} // namespace cdp3d
