#pragma once

// Index commun des pochettes (EF-COV-06, P9) : clé texte -> nom du fichier du cache. Le
// lecteur de CD y inscrit chaque pochette dont il connaît l'artiste et l'album, le lecteur
// USB y cherche avant toute requête réseau : un album déjà vu en CD n'est pas retéléchargé.
// Fichier JSON écrit de façon atomique ; ne dépend ni de SQLite ni du lecteur USB. Pas
// d'éviction (le cache n'en a pas non plus).

#include <filesystem>
#include <string>

namespace cdp {

// Minuscules, sans accents (lettres latines), la ponctuation devenant des espaces simples
std::string normalizeForCover(const std::string& utf8);

// sha1(artiste normalisé | album normalisé), en hexadécimal
std::string coverKey(const std::string& artist, const std::string& album);

class CoverIndex {
public:
    // `file` vide : cover_index.json dans le cache de l'application
    explicit CoverIndex(std::filesystem::path file = {});

    // Nom de base du fichier de cache (sans extension), ou vide
    std::string lookup(const std::string& key) const;
    // Inscrit ou remplace ; false : nom refusé ou fichier non écrit
    bool record(const std::string& key, const std::string& baseName);
    // Nom de base sûr : lettres, chiffres, « - » et « _ »
    static bool validBaseName(const std::string& name);

    const std::filesystem::path& file() const { return file_; }

private:
    std::filesystem::path file_;
};

} // namespace cdp
