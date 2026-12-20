#pragma once

// Un paquet de style chargé : polices, textes et deux arbres de boîtes (paysage et portrait).
// Les tailles sont celles de la maquette ; la vue les met à l'échelle de l'écran

#include "style/surface/text.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace cdpstyle {

enum class NodeType { Row, Column, Stack, Box, Text, Icon, Cover, Spectrum, Progress, Slider, List, Needle, Dial, Eye, Steps, Bulbs, Ripples };

struct Node {
    NodeType type{NodeType::Box};
    float width{-1}, height{-1};        // -1 : selon le contenu ou l'étirement
    float flex{0};
    float extra{0};                     // part de la place restante, en plus de la taille prévue
    float gap{0};
    float pad[4]{0, 0, 0, 0};           // haut, droite, bas, gauche
    std::string justify{"debut"};       // debut, centre, fin, entre
    std::string align{"etire"};         // etire, debut, centre, fin
    bool absolute{false};               // dans un empilement : position et taille propres
    float atX{0}, atY{0};

    float radius{0};
    bool hasFill{false}, hasActiveFill{false};
    Paint fill, activeFill;
    std::vector<Shadow> shadows, pressedShadows;
    float pressedOffset{0};
    float stripes{0}, stripePeriod{0};  // trame horizontale : épaisseur et pas
    bool stripesCrossed{false};         // toile : les fils se croisent en diagonale
    float cut{0};                       // pans coupés, à la place des coins arrondis
    float skew{0};                      // bords latéraux en biais (parallélogramme)
    float ring{0};                      // spectre en couronne : rayon intérieur, en part du rayon
    float border{0};                    // filet : épaisseur
    Color borderColor{};
    Color stripeColor;

    std::string text;                   // gabarit « {champ} » ou clé « @texte »
    std::string font;
    float size{16}, spacing{0}, line{1.3f};
    Color color{0, 0, 0, 255};
    bool hasActiveColor{false};
    Color activeColor;
    std::string textAlign{"gauche"};

    std::string command;
    int value{0};
    std::string condition;              // visible si
    std::string activeCondition;        // allumé si ; sinon, l'état de la commande

    // Icône : tracé SVG dans une vue de viewW × viewH
    std::string path;
    float viewW{24}, viewH{24}, strokeWidth{0};
    bool filled{true};

    // Indicateurs et listes
    int count{0};                       // barres ou lignes
    // Spectre : couleur des segments à partir d'une hauteur (0 à 1), du bas vers le haut
    std::vector<std::pair<float, Color>> steps;
    std::vector<Color> palette;         // spectre : couleurs qui se suivent par groupes de trois barres
    bool capitals{false};               // texte en majuscules
    bool display{false};                // afficheur : noir quand l'appareil est éteint
    bool matrix{false};                 // texte en caractères à points
    // Sans analyseur de spectre (cartes trop faibles) : la pochette sert de fond
    bool backdrop{false};               // fond : la pochette, sous le voile
    Color veil;
    bool coverHidden{false};            // vignette, inutile quand la pochette est en fond
    bool spectrumFrame{false};          // cadre du spectre, inutile sans lui
    int columns{0};                     // liste : grille de boutons à images, par pages
    float segment{0}, segmentPeriod{0}; // barres découpées ; liste : corps ; curseur : bouton
    std::string items;                  // « liste » ou « memoires »
    bool skipCurrent{false};            // liste : commencer après la ligne en cours
    Color dimColor;                     // rainure, seconde colonne
    bool tint{false};                   // fond : la première couleur vient de la pochette
    bool labels{false};                 // grille : numéro et libellé sous chaque bouton
    float rowPitch{0};                  // grille : hauteur voulue d'une rangée ; 0 : nombre fixe

    // Progression : avec `field`, barre de niveau (échelle « valeur -> part de 0 à 1 ») ; avec
    // `count`, forme d'onde décorative fixe
    // Aiguille (vu-mètre, repère de bouton tournant) : pivot dans la boîte, longueur depuis `inner`
    // jusqu'à `reach`, échelle « valeur -> degrés » (0 : vers le haut, sens horaire)
    std::string field;
    float pivotX{0}, pivotY{0}, inner{0}, reach{0};
    std::vector<std::pair<float, float>> scale;
    bool hasPeak{false};                // témoin de crête, allumé à partir de `peak`
    float peak{0}, peakX{0}, peakY{0}, peakRadius{4};
    Color peakColor;

    std::vector<Node> children;
};

// Couleurs et police des fenêtres des appareils
struct WindowStyle {
    Color veil{0, 0, 0, 150};
    Color panel{240, 240, 240, 255};
    Color key{215, 215, 215, 255};
    Color text{30, 30, 30, 255};
    Color dim{100, 100, 100, 255};
    Color accent{40, 80, 200, 255};
    std::string font;
};

struct Style {
    WindowStyle window;
    std::string id;
    std::map<std::string, std::unique_ptr<Font>> fonts;
    std::map<std::string, std::map<std::string, std::string>> texts;   // langue -> clé -> texte
    Node landscape, portrait;
    float landscapeW{0}, landscapeH{0}, portraitW{0}, portraitH{0};
};

// Charge le dossier d'un style. En cas d'échec, `errors` dit pourquoi et le style est inutilisable
bool loadStyle(const std::string& directory, Style& style, std::vector<std::string>& errors);

// Condition « champ », « !champ », « champ=valeur » ou « champ!=valeur »
bool parseCondition(const std::string& condition, std::string& field, std::string& value, bool& negated);

} // namespace cdpstyle
