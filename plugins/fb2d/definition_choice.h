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

// La définition retenue, ou nullptr si la liste est vide. `why` : une phrase qui explique le choix
const Variant* chooseVariant(const std::vector<Variant>& variants, const Request& request, std::string& why);

} // namespace fb2d
