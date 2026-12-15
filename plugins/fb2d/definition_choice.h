#pragma once

// Choix de la définition d'image à afficher (issue #34) parmi celles exportées par tools/export_2d :
//   <racine>/<appareil>/<finition>/<orientation>_<rapport>/<définition>/description.json
// Le choix part du mode réel de l'écran (framebuffer) : orientation d'après la forme de l'écran, puis la
// plus grande image qui y tient entière (à surface égale, la proportion la plus proche de l'écran). Rien n'est jamais agrandi ni
// réduit : une image plus petite que l'écran est centrée.

#include <filesystem>
#include <string>
#include <vector>

namespace fb2d {

struct Variant {
    std::filesystem::path folder;   // dossier de la définition (avec description.json)
    std::string device;             // « cd »
    std::string finish;             // « champagne »
    std::string ratio;              // « 16x9 »
    std::string definition;         // « fhd »
    bool portrait{false};
    bool compact{false};            // image d'un appareil de la pile (rapport « pile », 1920 x 300 unités)
    int width{0};
    int height{0};
};

struct Request {
    int screenWidth{0};
    int screenHeight{0};
    // « paysage » ou « portrait » ; vide : selon la forme de l'écran
    std::string orientation;
    // « LxH » (écran voulu, ou définition exacte si elle existe) ou nom d'une définition (« fhd ») ; vide : aucun
    std::string resolution;
};

// Toutes les définitions exportées d'un appareil et d'une finition (liste vide si le dossier manque)
std::vector<Variant> findVariants(const std::filesystem::path& root, const std::string& device,
                                  const std::string& finish);

// Finitions présentes pour un appareil, dans l'ordre alphabétique
std::vector<std::string> findFinishes(const std::filesystem::path& root, const std::string& device);

// « 1920x1080 » (ou « 1920×1080 ») ; false si ce n'est pas de cette forme
bool parseResolution(const std::string& text, int& width, int& height);

// Le mode pile (les trois appareils superposés) s'applique-t-il à cet écran ? Paysage à haute définition
// (largeur d'au moins 1280) en 16/9 ou 16/10 ; les écrans 4/3 et 5/3, les petits écrans et le portrait
// montrent un appareil à la fois. `orientation` et `resolution` de la demande comptent comme pour chooseVariant
bool wantsPile(const Request& request);

// Définition de la pile : la plus grande dont la scène entière (largeur x 9/16 de la largeur) tient dans
// l'écran ; `variants` : les images d'un appareil, rapport « pile ». nullptr s'il n'y en a pas
const Variant* choosePile(const std::vector<Variant>& variants, const Request& request, std::string& why);

// La définition retenue, ou nullptr (les images de la pile n'y entrent jamais) si la liste est vide. `why` : une phrase qui explique le choix
const Variant* chooseVariant(const std::vector<Variant>& variants, const Request& request, std::string& why);

} // namespace fb2d
