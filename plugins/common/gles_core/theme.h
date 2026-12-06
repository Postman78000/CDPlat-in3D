#pragma once

// Thèmes de l'interface (cahier §D). Un thème est un fichier JSON du pack (themes/<id>.json) qui
// choisit une finition (jeu de textures de la façade) et peut en surcharger les couleurs. Le code
// ne contient aucun thème : il lit la liste dans manifest.json (entrees/themes), applique le thème
// choisi à resolveFinish() et finishStyle(), et le mémorise dans theme.json (dossier des réglages).
//
//   Choix du thème, par priorité : variable CDPLAT_IN3D_FINISH (finition seule), thème mémorisé,
//   fichier de l'installeur, champagne. Thème inconnu ou illisible : repli sur « classique ».
//
// Commun à Windows et à Android : l'écran Paramètres dessiné par l'hôte (theme_overlay.h) n'est
// qu'une façade de ce gestionnaire.

#include "finish.h"

#include <filesystem>
#include <string>
#include <vector>

namespace cdp3d {

inline constexpr const char* kFallbackThemeId = "classique";

struct Theme {
    std::string id;
    std::string nameKey;      // clé de message du nom affiché
    Finish finish{Finish::Champagne};
    Rgb preview[3];           // vignette : façade, voyant, texte
    // Surcharges de FinishStyle ; absentes : valeurs de commun/finitions.json
    bool hasSpecular{false}, hasInk{false}, hasInkAlpha{false}, hasLedOff{false};
    Rgb specular, ink, ledOff;
    float inkAlpha{1.0f};
};

// Thèmes valides du pack courant, dans l'ordre du manifeste ; jamais vide (le thème de repli est
// recréé au besoin)
const std::vector<Theme>& themes();
// Lignes d'erreur des thèmes ignorés (fichier absent, JSON invalide, champ hors plage)
std::vector<std::string> themeErrors();

// Thème en service : le mémorisé s'il existe, sinon « classique »
const Theme& activeTheme();
// Vrai si l'utilisateur a choisi un thème (sinon, comportement historique : fichier de l'installeur)
bool themeChosen();
// Change de thème et le mémorise. false : identifiant inconnu (le thème actif est inchangé)
bool setActiveTheme(const std::string& id, std::string& error);
// Compteur incrémenté à chaque changement de thème
unsigned themeVersion();

// Surcharge les couleurs de `style` (finition `finish`) avec celles du thème choisi
FinishStyle themedStyle(Finish finish, FinishStyle style);
// Finition du thème choisi ; false : aucun thème choisi
bool themeFinish(Finish& finish);

// Fichier de mémorisation ; `directory` remplace le dossier des réglages (essais)
std::filesystem::path themeStateFile();
void setThemeStateDirectory(const std::filesystem::path& directory);
// Relit la liste et le choix (nouveau pack, essais)
void reloadThemes();

} // namespace cdp3d
