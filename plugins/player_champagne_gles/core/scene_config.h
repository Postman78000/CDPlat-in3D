#pragma once

// Mise en page (sections existantes de ressources.json) et paramètres 3D
// (section facultative "scene3d", cahier des charges §6).

#include "cd_tray_config.h"
#include "sequence_config.h"
#include "types.h"

#include <map>
#include <string>
#include <vector>

namespace cdp3d {

struct ButtonLayout {
    std::string name;
    Rect rect;
    int layer{1};
};

struct SceneLayout {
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

struct CameraConfig {
    float fovDeg{20.0f};
    float pitchDeg{4.0f};
    bool parallax{true};
    float parallaxYawDeg{3.0f};
    float parallaxPitchDeg{2.0f};
    float idlePeriodS{20.0f};
    float idleAmplitudeDeg{1.5f};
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

struct Scene3dConfig {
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

// Lit les deux parties. false si le JSON ou la section scene3d est invalide ;
// `error` précise alors la cause. Un fichier sans scene3d est valide.
bool parseSceneResources(const std::string& jsonText, SceneLayout& layout, Scene3dConfig& config,
                         std::string& error);

} // namespace cdp3d
