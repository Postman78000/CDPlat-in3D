#pragma once

// Mise en page (sections existantes de standard.json et compact.json) et paramètres 3D. Les valeurs
// de base viennent de appareils/cd/scene.json (aucune valeur d'apparence par défaut dans le code,
// EF-JSON-06) ; la section facultative "scene3d" d'une mise en page les surcharge.

#include "cd_tray_config.h"
#include "gles_core/camera_config.h"
#include "gles_core/sequence_config.h"
#include "gles_core/types.h"
#include "gles_core/blocks.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace cdp3d {

// Bloc d'un élément dans une mise en page compacte (cahier « Format compact et mode pile », §7)

struct ButtonLayout {
    std::string name;
    Rect rect;
    int layer{1};
    Block block{Block::Controls};   // utile seulement si la scène définit des blocs
    bool round{false};              // petit bouton rond entouré d'un anneau lumineux
};

// Curseur de volume : zone touchable, rainure et poignée (mêmes cotes que le lecteur USB)
struct VolumeSliderLayout {
    Rect zone;
    Rect groove;
    float knobWidth{};
    float knobHeight{};
    bool present{false};
    // Bouton rotatif à la place du curseur (format compact, certaines finitions) : même zone
    // d'appui, agrandie à `rotaryDiameter`, centrée sur l'ancienne
    std::vector<std::string> rotaryFinishes;
    float rotaryDiameter{0};
    float rotaryHeight{0};
    bool rotary{false};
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

    Rect lcdFrame;
    Rect lcdTop;
    Point msg1;
    Point msg2;
    Rect lcdBottom;
    Rect equalizer;
    Rect coverFrame;
    int equalizerColumns{};
    int equalizerRows{};
    bool equalizerStereo{false};

    Rect btPopup;
    std::vector<Point> btLines;          // positions msgN_top_left
    float btZoom{};
    Rect irPopup;

    const ButtonLayout* button(const std::string& name) const;
};

struct MaterialConfig {
    Rgb color;
    bool concentric{false};   // brossage : concentrique ou horizontal
    float brushStrength{};
    float roughness{};
};

struct ButtonStyle {
    std::string icon;
    Rgb ledOn;
    Rgb ledOff;
};

struct FacadeConfig {
    float thickness{};
    float cornerRadius{};
    float bevel{};
    Rect drawer;   // tiroir CD ; largeur nulle = absent
    bool screws{};
};

struct ButtonShape {
    float height{};
    float travel{};
    float cornerRadius{};
    float bevel{};
    float wellDepth{};
    float margin{};      // jeu entre le bouton et la zone de la mise en page
};

struct AnimationConfig {
    float pressMs{};
    float releaseMs{};
    float releaseOvershoot{};
    float ledMs{};
    float ledDecayMs{};
    float blinkMs{};
    float longPressMs{};
    float popupOpenMs{};
    float popupCloseMs{};
    float powerOnMs{};
    float eqSweepMs{};
    float countdownMs{};
    float selectionMs{};
    float coverMs{};
    float coverFadeMs{};
    float lcdFadeMs{};
};

struct Scene3dConfig {
    // Dimensions de la scène : 1024 x 600 sauf section scene3d.format
    SceneFormat format{};
    BlockSpan controlsSpan;
    BlockSpan displaysSpan;
    CameraConfig camera;
    std::string quality{"auto"};
    MaterialConfig facade;
    MaterialConfig button;
    Rgb lcdBackground;
    FacadeConfig facadeShape;
    CdTrayConfig tray;
    SequenceConfig sequence;
    // Fixés par le plugin : finition choisie et dossier de ses textures (vide :
    // métal brossé calculé par le programme)
    Finish finish{Finish::Champagne};
    std::string textureDir;    // UTF-8
    float finishTile{}; // unités couvertes par une répétition
    ButtonShape buttonShape;
    std::map<std::string, ButtonStyle> buttons;
    AnimationConfig animations;
    float equalizerDecayMs{};

    // Style d'un bouton, avec les valeurs par défaut (icône du même nom)
    ButtonStyle style(const std::string& name) const;
    ButtonStyle defaultButtonStyle;   // icône du même nom, voyants par défaut (scene.json : button_style)
};

// Main gauche : échange les deux blocs sans retourner leur contenu (§8). Le bloc de gauche prend
// la place du bloc de droite, aligné sur son bord extérieur, et réciproquement ; la position d'un
// élément à l'intérieur de son bloc ne change pas. Sans blocs, ne fait rien. Appliquée deux fois,
// redonne la mise en page d'origine.
void swapBlocks(SceneLayout& layout, Scene3dConfig& config);
// Après swapBlocks et le choix de la finition : active le bouton rotatif de volume si la finition
// en fait partie (zone d'appui agrandie), sinon garde le curseur
void applyFinishControls(SceneLayout& layout, const Scene3dConfig& config);

// Valeurs de base du pack (appareils/cd/scene.json, commun/camera.json et sequences.json), sans
// mise en page. false + `error` si un champ manque ou sort de sa plage.
bool loadSceneBase(SceneLayout& layout, Scene3dConfig& config, std::string& error);

// Lit les deux parties. false si le JSON ou la section scene3d est invalide ;
// `error` précise alors la cause. Un fichier sans scene3d est valide.
bool parseSceneResources(const std::string& jsonText, SceneLayout& layout, Scene3dConfig& config,
                         std::string& error);

} // namespace cdp3d
