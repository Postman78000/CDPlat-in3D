#pragma once

// Mise en page de la façade du lecteur USB, lue dans usb.json (§9.1, §9.7) : le
// rendu ne contient aucune coordonnée en dur. Unités de la scène 1024x600, origine
// en haut à gauche. Commune à la 3D et à la page 2D

#include "gles_core/types.h"
#include "key_sequence.h"

#include <string>
#include <vector>

namespace usbsurf {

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
};

struct FacadeLayout {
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
// usb.json intégré au programme
const std::string& builtInLayoutJson();

} // namespace usbsurf
