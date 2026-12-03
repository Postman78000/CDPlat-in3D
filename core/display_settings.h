#pragma once

// Réglages d'affichage : type d'écran et main (cahier « Format compact et mode pile », §5).
// Sans dépendance graphique. Le mode se déduit du type d'écran : 16/9 et 16/10 donnent la pile
// des trois appareils compacts, 4/3 le mode simple actuel. Sans aucun réglage : 4/3, droite,
// soit exactement le comportement de la version 3.2.x.

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace cdp {

enum class ScreenType { Ratio4x3, Ratio16x9, Ratio16x10 };
enum class Hand { Right, Left };       // Right : commandes à gauche, afficheurs à droite
enum class DisplayMode { Simple, Stack };

struct DisplaySettings {
    ScreenType screen{ScreenType::Ratio4x3};
    Hand hand{Hand::Right};

    DisplayMode mode() const {
        return screen == ScreenType::Ratio4x3 ? DisplayMode::Simple : DisplayMode::Stack;
    }
};

// Valeurs connues d'une source ; une clé absente ou invalide reste vide
struct PartialDisplaySettings {
    std::optional<ScreenType> screen;
    std::optional<Hand> hand;
    bool found{false};     // fichier lu
};

// « 4-3 », « 16-9 », « 16-10 » (« / » et « : » acceptés) ; « droite », « gauche ». Majuscules
// et espaces autour ignorés. false : valeur inconnue
bool parseScreenType(const std::string& text, ScreenType& out);
bool parseHand(const std::string& text, Hand& out);
const char* toString(ScreenType screen);   // « 4-3 », « 16-9 », « 16-10 »
const char* toString(Hand hand);           // « droite », « gauche »

// Valeurs textuelles brutes (option de lancement ou variable d'environnement), vides si absentes.
// Une valeur invalide est ignorée et ajoutée à `warnings`
PartialDisplaySettings fromText(const std::string& screen, const std::string& hand,
                                const char* origin, std::vector<std::string>& warnings);

// Lignes « clé=valeur » (clés ecran et main), « # » pour un commentaire : affichage.conf de
// l'installeur
PartialDisplaySettings loadInstallerFile(const std::filesystem::path& file,
                                         std::vector<std::string>& warnings);
// affichage.json de l'utilisateur : {"ecran": "16-9", "main": "gauche"}
PartialDisplaySettings loadUserFile(const std::filesystem::path& file,
                                    std::vector<std::string>& warnings);
// Écriture atomique (fichier temporaire puis renommage) ; false en cas d'échec
bool saveUserFile(const std::filesystem::path& file, const DisplaySettings& settings);

// Priorité (EF-CFG-02), du plus fort au plus faible : option, environnement, utilisateur,
// installeur, défauts. Chaque clé est résolue séparément.
DisplaySettings resolveDisplaySettings(const PartialDisplaySettings& option,
                                       const PartialDisplaySettings& environment,
                                       const PartialDisplaySettings& user,
                                       const PartialDisplaySettings& installer);

// Emplacements. CDPLAT_IN3D_STATE_DIR remplace les deux dossiers (tests, diagnostic)
//  utilisateur : <réglages>/affichage.json
//  installeur  : Windows <dossier du programme>\affichage.conf ; Linux /etc/cdplat-in3d/
std::filesystem::path displayUserFile();
std::filesystem::path displayInstallerFile();

// Tout en un : lit CDPLAT_IN3D_ECRAN et CDPLAT_IN3D_MAIN, les deux fichiers, applique la
// priorité. `optionScreen` et `optionHand` : valeurs de --ecran et --main, vides si absentes
DisplaySettings loadDisplaySettings(const std::string& optionScreen, const std::string& optionHand,
                                    std::vector<std::string>& warnings);

} // namespace cdp
