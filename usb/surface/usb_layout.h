#pragma once

// Mise en page de la façade du lecteur USB, lue dans usb.json (§9.1, §9.7) : le
// rendu ne contient aucune coordonnée en dur. Unités de la scène 1024x600, origine
// en haut à gauche. Commune à la 3D et à la page 2D

#include "gles_core/blocks.h"
#include "gles_core/types.h"
#include "key_sequence.h"

#include <string>
#include <vector>

namespace usbsurf {

using cdp3d::Block;
using cdp3d::BlockSpan;
using cdp3d::Point;
using cdp3d::Rect;
using cdp3d::Rgb;

enum class Kind {
    Plate,        // plaque
    Screw,        // vis
    KeyName,      // nom_cle
    Port,         // port
    Led,          // voyant
    Engraving,    // gravure
    ModeKey,      // touche_mode : ALEA, REPET., NAVIG.
    Key,          // touche
    Cover,        // pochette
    Lcd           // afficheur
};

struct Element {
    std::string id;
    Kind kind{Kind::Key};
    Rect rect;
    float radius{0};
    std::string command;
    std::string icon;
    std::string text;
    std::string role;
    Block block{Block::None};   // bloc d'une scène compacte ; aucun : reste en place
    float size{12};
    float spacing{0};
    Point center() const { return {rect.cx(), rect.cy()}; }
};

struct LcdLine {
    float y{0};
    float dot{};
};

struct LcdLayout {
    float margin{};
    LcdLine state;
    LcdLine text;
    LcdLine bottom;
    Rect bottomZone;   // relatif à la fenêtre
    int columns{};
    int rows{};
};

// Curseur de volume (§9.7)
struct SliderLayout {
    Rect zone;
    Rect groove;
    float knobWidth{};
    float knobHeight{};
    Rect mute;
    // Bouton rotatif à la place du curseur (format compact, certaines finitions) : zone d'appui
    // carrée de `rotaryDiameter`, centrée sur l'ancienne
    std::vector<std::string> rotaryFinishes;
    float rotaryDiameter{0};
    float rotaryHeight{0};
    bool rotary{false};
    bool present() const { return zone.w > 0; }
    bool hasMute() const { return mute.w > 0; }
};

struct FacadeLayout {
    // Dimensions de la scène (1024 x 600 sauf section « scene ») et blocs d'une scène compacte
    cdp3d::SceneFormat format{cdp3d::kStandardFormat};
    BlockSpan controlsSpan;
    BlockSpan displaysSpan;
    Rgb lcdColor = Rgb::bytes(58, 123, 255);
    Rgb accent = Rgb::bytes(233, 164, 76);
    Rgb error = Rgb::bytes(255, 60, 44);
    std::vector<Element> elements;
    LcdLayout lcd;
    SliderLayout slider;
    KeySequenceConfig sequence;   // animation d'insertion et de retrait (§10)

    const Element* find(const std::string& id) const;
    const Element* first(Kind kind) const;
    // Élément touchable portant cette commande
    const Element* byCommand(const std::string& command) const;
    // Touches et touches de mode
    std::vector<const Element*> controls() const;
    // Étend la mise en page à `target` (écran de proportion quelconque, layout_fit.h) sans
    // déformer aucun élément ; sans effet si `target` n'est pas plus grand que la scène actuelle
    void fitTo(cdp3d::SceneFormat target);
    // Retire les éléments portant l'une de ces commandes (bascule vers le CD sans lecteur de CD)
    void removeCommands(const std::vector<std::string>& commands);
};

// false : `error` précise la cause. Les rectangles hors de la scène sont refusés
bool parseFacadeLayout(const std::string& json, FacadeLayout& out, std::string& error);
// Échange les deux blocs pour un utilisateur gaucher (sans effet sur une scène sans blocs).
// Appliqué deux fois, redonne la mise en page d'origine ; les textes ne sont jamais retournés
void swapBlocks(FacadeLayout& layout);
// Après swapBlocks : active le bouton rotatif de volume si `finishName` (« argent », « noir »...) en
// fait partie, sinon garde le curseur
void applyFinishControls(FacadeLayout& layout, const std::string& finishName);
// usb.json intégré au programme
const std::string& builtInLayoutJson();
// usb_compact.json : lecteur de 1920 x 300, commandes à gauche
const std::string& builtInCompactLayoutJson();
// portrait.json : lecteur de 600 x 1024, téléphone tenu droit (cahier Android, EF-AND-30)
const std::string& builtInPortraitLayoutJson();
// wide.json : lecteur de 1080 x 480, téléphone tenu en travers (cahier Android, EF-AND-30)
const std::string& builtInWideLayoutJson();

} // namespace usbsurf
