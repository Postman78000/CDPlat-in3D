#pragma once

// Mise en page d'une façade du tuner, lue dans webradio.json (§6) : le rendu ne
// contient aucune coordonnée en dur. Unités de la scène 1024x600, origine en
// haut à gauche

#include "gles_core/blocks.h"
#include "radio_popup.h"
#include "gles_core/types.h"

#include <map>
#include <string>
#include <vector>

namespace radio3d {

using cdp3d::Block;
using cdp3d::BlockSpan;
using cdp3d::Point;
using cdp3d::Rect;
using cdp3d::Rgb;

enum class Kind {
    Key,            // touche
    PresetKey,      // touche_memoire
    Knob,           // bouton_rotatif
    RoundButton,    // bouton_rond
    Led,            // voyant
    LedBar,         // barre_voyants
    Lcd,
    Logo,
    VuMeter,        // vu_metre
    Dial,           // cadran
    Engraving,      // gravure
    Plate,          // plaque
    Screw,          // vis
    Network,        // indicateur_reseau
    StreamFlags,    // indicateur_flux
    VolumeValue,    // valeur_volume
    Slider          // curseur_volume : curseur vertical de volume
};

enum class Align { Left, Center, Right };
enum class LedPlace { None, Left, Top, Bar, Tile };   // voyant d'une touche mémoire ; Tile : tuile Android (logo, nom)
enum class Mark { Line, Dot };                  // repère d'un bouton rotatif

struct Element {
    std::string id;
    Kind kind{Kind::Key};
    Rect rect;                 // cercle : rectangle englobant
    float radius{0};           // boutons ronds et rotatifs, voyants, vis
    std::string command;
    std::string icon;
    std::string text;
    std::string role;
    std::string value;         // « pays » : code du pays sur la touche
    float size{12};            // corps du texte
    float spacing{0};          // espacement des lettres
    Align align{Align::Center};
    LedPlace led{LedPlace::None};
    bool legend{false};        // genre de la station sous le chiffre
    Mark mark{Mark::Line};
    Rgb color{0.9f, 0.9f, 0.9f};
    bool hasColor{false};
    float height{14};
    bool emissive{false};
    int layer{0};              // 1 : posé sur le bandeau en relief
    Block block{Block::None};  // bloc d'une scène compacte ; aucun : reste en place
    int segments{8};
    bool dot{false};           // pastille : voyant à gauche du texte, allumé selon l'état (Android)

    bool round() const { return radius > 0; }
    Point center() const { return {rect.cx(), rect.cy()}; }
};

struct LcdLayout {
    float margin{};
    // Ordonnées des lignes, relatives à la fenêtre ; négative : absente
    float state{-1}, name{-1}, title{-1}, buffer{-1}, details{-1};
    Rect analyzer{0, 0, 0, 0};   // relatif à la fenêtre ; largeur nulle : absent
    Rect signal{0, 0, 0, 0};
    int columns{};
    int rows{};
    float stateDot{}, nameDot{}, titleDot{}, detailsDot{};   // obligatoires pour une ligne utilisée
    // Afficheur Android : le texte du nom, du titre et des détails commence à `textLeft` (le logo
    // est à gauche) ; le titre peut occuper deux lignes (`title2` : ordonnée de la seconde)
    float textLeft{0};
    float title2{-1};
};

struct DialLayout {
    // Ordonnées relatives au rectangle du cadran
    float genres{0};
    float tickTop{}, tickBottom{};
    float numbers{};
    float needleTop{}, needleBottom{};
};

struct FacadeLayout {
    int number{1};
    // Dimensions de la scène (1024 x 600 sauf section « scene ») et blocs d'une scène compacte
    cdp3d::SceneFormat format{cdp3d::kStandardFormat};
    BlockSpan controlsSpan;
    BlockSpan displaysSpan;
    Rgb lcdColor = Rgb::bytes(58, 123, 255);
    Rgb accent = Rgb::bytes(233, 164, 76);
    std::string originalFinish{"champagne"};
    std::vector<Element> elements;   // dans l'ordre alphabétique des identifiants
    LcdLayout lcd;
    DialLayout dial;
    PopupLayout popups;   // popups du pays et du décodeur

    const Element* find(const std::string& id) const;
    const Element* first(Kind kind) const;
    // Éléments touchables : touches et boutons
    std::vector<const Element*> controls() const;
    // Étend la mise en page à `target` (écran de proportion quelconque, layout_fit.h) sans
    // déformer aucun élément ; sans effet si `target` n'est pas plus grand que la scène actuelle
    void fitTo(cdp3d::SceneFormat target);
    // Retire les éléments portant l'une de ces commandes (touche CD sans lecteur de CD)
    void removeCommands(const std::vector<std::string>& commands);
};

// Façade 1 à 3 de webradio.json. Les valeurs hors de la scène sont bornées.
// false : `error` précise la cause
bool parseFacadeLayout(const std::string& json, int facade, FacadeLayout& out,
                       std::string& error);
// Échange les deux blocs pour un utilisateur gaucher (sans effet sur une scène sans blocs).
// Appliqué deux fois, redonne la mise en page d'origine ; les textes ne sont jamais retournés
void swapBlocks(FacadeLayout& layout);
// Popups de la façade : standard, ou posés sur l'afficheur en scène compacte
PopupLayout popupsFor(const FacadeLayout& layout);
// Contenu du webradio.json intégré au programme
const std::string& builtInLayoutJson();
// webradio_compact.json : trois façades de 1920 x 300, commandes à gauche
const std::string& builtInCompactLayoutJson();
// portrait.json : trois façades de 600 x 1024, téléphone tenu droit (cahier Android, EF-AND-30)
const std::string& builtInPortraitLayoutJson();
// wide.json : trois façades de 1080 x 480, téléphone tenu en travers (cahier Android, EF-AND-30)
const std::string& builtInWideLayoutJson();

} // namespace radio3d
