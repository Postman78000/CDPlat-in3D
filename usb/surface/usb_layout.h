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
    float dot{3};
};

struct LcdLayout {
    float margin{26};
    LcdLine state{30, 2.9f};
    LcdLine text{78, 4.6f};
    LcdLine bottom{262, 2.3f};
    Rect bottomZone{26, 112, 625, 120};   // relatif à la fenêtre
    int columns{14};
    int rows{12};
};

// Curseur de volume (§9.7)
struct SliderLayout {
    Rect zone{926, 48, 56, 96};
    Rect groove{951, 58, 6, 76};
    float knobWidth{40};
    float knobHeight{16};
    Rect mute{926, 144, 56, 18};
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
};

// false : `error` précise la cause. Les rectangles hors de la scène sont refusés
bool parseFacadeLayout(const std::string& json, FacadeLayout& out, std::string& error);
// Échange les deux blocs pour un utilisateur gaucher (sans effet sur une scène sans blocs).
// Appliqué deux fois, redonne la mise en page d'origine ; les textes ne sont jamais retournés
void swapBlocks(FacadeLayout& layout);
// usb.json intégré au programme
const std::string& builtInLayoutJson();
// usb_compact.json : lecteur de 1920 x 300, commandes à gauche
const std::string& builtInCompactLayoutJson();

} // namespace usbsurf
