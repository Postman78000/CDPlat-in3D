#pragma once

// Réglages du tuner : sections « bande », « genres », « audio » et « annuaire »
// de webradio.json (§6), et choix faits à l'installation dans webradio.conf (§7)

#include <filesystem>
#include <string>
#include <vector>

namespace webradio {

struct GenreRule {
    std::string name;
    std::vector<std::string> tags;
};

// Table du §3.2, dans l'ordre du cadran. MONDE est aussi le genre par défaut
std::vector<GenreRule> defaultGenres();

struct EngineConfig {
    // Bande
    int bandStations{64};
    int placesPerGenre{4};
    std::vector<GenreRule> genres = defaultGenres();
    std::string fallbackGenre{"MONDE"};
    // Audio
    double bufferStartS{2.0};
    double bufferCapacityS{8.0};
    double vuReferenceDbfs{-18.0};
    // Annuaire
    bool countClicks{false};
    double cacheHours{24.0};
};

// Lit les sections ci-dessus. Les valeurs absentes gardent leur défaut, les
// valeurs hors limites sont bornées. false : JSON invalide (`error`)
bool parseEngineConfig(const std::string& jsonText, EngineConfig& config, std::string& error);

// Choix de l'installation (fichier « clé=valeur » en UTF-8)
struct InstallChoices {
    int facade{1};                      // 1 à 3
    std::string finish{"champagne"};    // champagne, argent, noir
    std::string country{"FR"};
    std::vector<std::string> aacDecoders;   // vide : ordre par défaut du système
    std::string ffmpegAacDir;
};

// Une valeur invalide est ignorée : la valeur par défaut reste
InstallChoices parseInstallChoices(const std::string& text);
// webradio.conf : à côté de l'exécutable (Windows),
// /etc/cdplat-in3d/webradio.conf (Linux)
std::filesystem::path installedRadioFile(const std::filesystem::path& executableDir);

bool isCountryCode(const std::string& code);   // deux lettres majuscules

} // namespace webradio
