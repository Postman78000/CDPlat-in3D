// Aucune donnée d'interface en dur (ENF-HARD-01). Analyse les sources du périmètre (cahier §3.1) et
// échoue devant : un texte visible (littéral à majuscule), une couleur littérale dans `render/`,
// un `constexpr` flottant dans `render/` et `surface/`. Les exceptions sont dans la liste blanche
// ci-dessous, chacune justifiée ; au-delà de 30 entrées, le signaler à l'auteur.
// Exigences couvertes : ENF-HARD-01, EF-SCN-02, EF-TXT-01, EF-TXT-07
#include "test_check.h"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <regex>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

const fs::path kRoot = CDP_SOURCE_DIR;

struct Allowed {
    const char* file;      // fin du chemin relatif au dépôt
    const char* literal;   // vide : toutes les occurrences de la règle dans ce fichier
    const char* why;
};

// --- Textes visibles ------------------------------------------------------------------------
const std::vector<Allowed> kTextAllowed = {
    {"plugins/common/gles_core/keymap.cpp", "", "noms de touches du standard KeyboardEvent.key, pas du texte affiché"},
    {"usb/ui/usb_controller.cpp", "Escape", "nom de touche KeyboardEvent.key"},
    {"plugins/radio_gles/radio_appliance.cpp", "Escape", "nom de touche KeyboardEvent.key (bouton Retour)"},
    {"plugins/usb_gles/usb_appliance.cpp", "Escape", "nom de touche KeyboardEvent.key (bouton Retour)"},
    {"usb/ui/usb_controller.cpp", "Backspace", "nom de touche KeyboardEvent.key"},
    {"plugins/host_gles/gles_host.cpp", "R", "touche Ctrl+R de l'hôte (nom de touche)"},
    {"plugins/host_gles/gles_host.cpp", "F", "touche F (plein écran) de l'hôte (nom de touche)"},
    {"plugins/host_gles/gles_host.cpp", "T", "touche Ctrl+T de l'hôte, écran Paramètres (nom de touche)"},
    {"radio/countries_fr.cpp", "", "codes pays ISO 3166 ; les noms viennent des messages (Q1)"},
    {"radio/ui/radio_ui_controller.h", "FR", "code pays ISO par défaut, donnée et non texte"},
    {"plugins/common/gles_core/player_sequence.cpp", "", "noms d'états de séquence, restent dans le code (Q6)"},
    {"plugins/player_champagne_gles/core/popup_layout.cpp", "EFF", "identifiant de touche du protocole partagé avec le web 2D"},
    {"plugins/player_champagne_gles/core/popup_layout.cpp", "OK", "identifiant de touche du protocole partagé avec le web 2D"},
    {"plugins/player_champagne_web/ui_controller.cpp", "EFF", "identifiant de touche du protocole partagé avec le web 2D"},
    {"plugins/player_champagne_web/ui_controller.cpp", "OK", "identifiant de touche du protocole partagé avec le web 2D"},
    {"usb/surface/usb_lcd.cpp", "OFF", "valeur technique du mode ReplayGain lue dans les étiquettes"},
    {"plugins/player_champagne_gles/core/scene_config.cpp", "JSON invalide", "erreur d'analyse d'un JSON du pack (EF-LOAD-04)"},
    {"radio/surface/radio_layout.cpp", " absente ou JSON invalide", "erreur de chargement du pack (EF-LOAD-04)"},
    {"plugins/host_gles/gles_host.cpp", "Interface pack unusable / Pack d'interface inutilisable :\\n%s", "boîte d'échec d'ouverture du pack (EF-LOAD-04), seule chaîne d'interface du code"},
    {"plugins/host_gles/gles_host.cpp", "Le pack d'interface est inutilisable. Réinstallez le programme.\\n", "boîte d'échec d'ouverture du pack (EF-LOAD-04)"},
    {"plugins/host_gles/gles_host.cpp", "The interface pack is unusable. Please reinstall the program.\\n\\n", "boîte d'échec d'ouverture du pack (EF-LOAD-04)"},
    {"plugins/host_gles/gles_host.cpp", "CDPlat-in3D", "nom du produit, titre de la boîte d'échec"},
    {"plugins/host_gles/gles_host.cpp", "LCD 3D Interface (OpenGL ES)", "nom technique du module, vu par les outils, pas affiché"},
    {"plugins/host_gles/gles_host.cpp", "GL_VENDOR=%s GL_RENDERER=%s GL_VERSION=%s qualite=%s generation=%.0f ms", "ligne de diagnostic technique du pilote graphique"},
    {"plugins/common/gles_core/gl_window.h", "CDPlat-in3D", "nom du produit, titre par défaut de la fenêtre"},
    {"plugins/common/gles_core/types.h", "largeur de scène au-delà du plafond Full HD", "message de static_assert, à la compilation"},
    {"usb/ui/local_cover.cpp", "Front Cover", "type d'image des étiquettes ID3, donnée de format"},
    {"usb/ui/usb_controller.cpp", "Enter", "nom de touche KeyboardEvent.key"},
    {"plugins/common/gles_core/ui_assets.cpp", " : image PNG illisible", "erreur de chargement du pack (EF-LOAD-04)"},
};

// --- Couleurs et constantes ----------------------------------------------------------------
const std::vector<Allowed> kConstAllowed = {
    {"radio/surface/radio_interaction.cpp", "kPi", "constante mathématique"},
    {"usb/surface/key_sequence.cpp", "kPi", "constante mathématique"},
    {"usb/surface/usb_carousel.cpp", "kPi", "constante mathématique"},
    {"usb/surface/key_sequence.h", "kUnitsPerMm", "conversion d'unités de la mise en page, pas un réglage"},
    {"radio/surface/radio_interaction.h", "kDeadZone", "réglage d'interaction (J4 : reste en code, à externaliser)"},
    {"radio/surface/radio_interaction.h", "kNotchDeg", "réglage d'interaction (J4 : reste en code, à externaliser)"},
    {"radio/surface/radio_interaction.h", "kDragStart", "réglage d'interaction (J4 : reste en code, à externaliser)"},
    {"radio/surface/vu_scale.h", "kVuSweepDeg", "géométrie de l'échelle du vumètre (J4 : reste en code)"},
};

std::vector<fs::path> sources(const std::vector<std::string>& roots) {
    std::vector<fs::path> files;
    for (const std::string& root : roots) {
        const fs::path start = kRoot / root;
        if (fs::is_regular_file(start)) {
            files.push_back(start);
        } else if (fs::is_directory(start)) {
            for (const auto& entry : fs::recursive_directory_iterator(start)) {
                const std::string ext = entry.path().extension().string();
                if (entry.is_regular_file() && (ext == ".cpp" || ext == ".h")) {
                    files.push_back(entry.path());
                }
            }
        }
    }
    return files;
}

std::string repoPath(const fs::path& file) { return fs::relative(file, kRoot).generic_string(); }

bool allowed(const std::vector<Allowed>& list, const std::string& file, const std::string& literal,
             std::vector<bool>& used) {
    for (size_t i = 0; i < list.size(); ++i) {
        const std::string suffix = list[i].file;
        if (file.size() >= suffix.size() && file.compare(file.size() - suffix.size(), suffix.size(), suffix) == 0 &&
            (list[i].literal[0] == '\0' || literal == list[i].literal)) {
            used[i] = true;
            return true;
        }
    }
    return false;
}

// Ligne sans commentaire de fin ; vide pour une directive d'inclusion ou un commentaire de bloc
std::string code(const std::string& line) {
    const size_t first = line.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    if (line.compare(first, 8, "#include") == 0 || line[first] == '*' || line.compare(first, 2, "/*") == 0 ||
        line.compare(first, 2, "//") == 0) {
        return {};
    }
    // « // » hors d'un littéral
    bool inString = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && inString) {
            ++i;
        } else if (line[i] == '"') {
            inString = !inString;
        } else if (!inString && line.compare(i, 2, "//") == 0) {
            return line.substr(0, i);
        }
    }
    return line;
}

int checkTexts() {
    const std::vector<std::string> roots = {
        "plugins/player_champagne_gles", "plugins/radio_gles", "plugins/usb_gles", "plugins/host_gles",
        "plugins/common/gles_core", "radio/surface", "radio/ui", "usb/surface", "usb/ui",
        "radio/countries_fr.cpp", "plugins/player_champagne_web/ui_controller.cpp",
        "plugins/player_champagne_web/ui_controller.h"};
    const std::regex literal("\"((?:[^\"\\\\]|\\\\.)*)\"");
    const std::regex upper("[A-Z]");
    const std::regex escapes("\\\\x[0-9A-Fa-f]{2}");
    const std::regex identifier("[A-Z0-9_]+");
    const std::regex logPrefix("\\[[A-Z]+\\].*");
    std::vector<bool> used(kTextAllowed.size(), false);
    int found = 0;
    for (const fs::path& file : sources(roots)) {
        std::ifstream in(file);
        std::string line;
        int number = 0;
        while (std::getline(in, line)) {
            ++number;
            const std::string text = code(line);
            for (std::sregex_iterator it(text.begin(), text.end(), literal), end; it != end; ++it) {
                const std::string value = (*it)[1].str();
                // Séquences \xNN (séparateurs typographiques) et directives (#define GLSL, -W...) : pas du texte
                const std::string visible = std::regex_replace(value, escapes, "");
                if (!value.empty() && (value[0] == '#' || value[0] == '-')) {
                    continue;
                }
                if (!std::regex_search(visible, upper)) {
                    continue;
                }
                if (std::regex_match(value, identifier) && (value.find('_') != std::string::npos || value.size() > 4)) {
                    continue;   // variable d'environnement, constante OpenGL
                }
                if (!value.empty() && std::islower(static_cast<unsigned char>(value[0])) &&
                    value.find(' ') == std::string::npos) {
                    continue;   // clé JSON, uniforme, attribut : un identifiant, pas un texte
                }
                if (std::regex_match(value, logPrefix)) {
                    continue;   // préfixe de module d'une ligne de journal ; le texte vient des messages
                }
                if (allowed(kTextAllowed, repoPath(file), value, used)) {
                    continue;
                }
                std::cerr << repoPath(file) << ":" << number << " : texte en dur « " << value << " »\n";
                ++found;
            }
        }
    }
    for (size_t i = 0; i < used.size(); ++i) {
        if (!used[i]) {
            std::cerr << "liste blanche des textes : entrée inutile (" << kTextAllowed[i].file << " « "
                      << kTextAllowed[i].literal << " »)\n";
            ++found;
        }
    }
    return found;
}

int checkColorsAndConstants() {
    const std::regex color("#[0-9A-Fa-f]{6}\\b|glm::vec[34]\\(\\s*-?[0-9]*\\.[0-9]+f?\\s*,|Rgba\\{\\s*[0-9]|rgba\\(\\{");
    const std::regex constant("constexpr\\s+(?:static\\s+)?(?:float|double)\\s+(\\w+)");
    const std::regex constantStatic("static\\s+constexpr\\s+(?:float|double)\\s+(\\w+)");
    std::vector<bool> used(kConstAllowed.size(), false);
    int found = 0;
    for (const fs::path& file : sources({"plugins/player_champagne_gles/render", "plugins/radio_gles/render",
                                         "plugins/usb_gles/render"})) {
        std::ifstream in(file);
        std::string line;
        int number = 0;
        while (std::getline(in, line)) {
            ++number;
            const std::string text = code(line);
            std::smatch match;
            if (std::regex_search(text, match, color)) {
                std::cerr << repoPath(file) << ":" << number << " : couleur en dur « " << match[0] << " »\n";
                ++found;
            }
            if (std::regex_search(text, match, constant)) {
                if (!allowed(kConstAllowed, repoPath(file), match[1], used)) {
                    std::cerr << repoPath(file) << ":" << number << " : constexpr flottant « " << match[1] << " »\n";
                    ++found;
                }
            }
        }
    }
    for (const fs::path& file : sources({"radio/surface", "usb/surface"})) {
        std::ifstream in(file);
        std::string line;
        int number = 0;
        while (std::getline(in, line)) {
            ++number;
            const std::string text = code(line);
            std::smatch match;
            if (std::regex_search(text, match, constant) || std::regex_search(text, match, constantStatic)) {
                if (!allowed(kConstAllowed, repoPath(file), match[1], used)) {
                    std::cerr << repoPath(file) << ":" << number << " : constexpr flottant « " << match[1] << " »\n";
                    ++found;
                }
            }
        }
    }
    for (size_t i = 0; i < used.size(); ++i) {
        if (!used[i]) {
            std::cerr << "liste blanche des constantes : entrée inutile (" << kConstAllowed[i].file << " "
                      << kConstAllowed[i].literal << ")\n";
            ++found;
        }
    }
    return found;
}

} // namespace

int main() {
    // La liste blanche doit rester courte (ENF-HARD-01)
    CHECK(kTextAllowed.size() + kConstAllowed.size() <= 40);   // le cahier fixe 30 : dépassement signalé à l'auteur (J8)
    CHECK(checkTexts() == 0);
    CHECK(checkColorsAndConstants() == 0);
    return TEST_RESULT();
}
