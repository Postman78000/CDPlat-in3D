#pragma once

// Index commun des pochettes (EF-COV-06, P9) : clé texte -> nom du fichier du cache. Le
// lecteur de CD y inscrit chaque pochette dont il connaît l'artiste et l'album, le lecteur
// USB y cherche avant toute requête réseau : un album déjà vu en CD n'est pas retéléchargé.
// Table « cover_index » de la base unique de l'utilisateur (issue #26) ; les images restent des
// fichiers dans le dossier des pochettes (`coverDir()`), l'index n'en garde que les noms.
// L'ancien `cover_index.json` est importé une fois. Ne dépend pas du lecteur USB. Pas d'éviction.

#include <filesystem>
#include <string>

namespace cdp {

// Minuscules, sans accents (lettres latines), la ponctuation devenant des espaces simples
std::string normalizeForCover(const std::string& utf8);

// sha1(artiste normalisé | album normalisé), en hexadécimal
std::string coverKey(const std::string& artist, const std::string& album);

// Base qui porte l'index des images de `imagesDir` : la base unique de l'utilisateur pour le
// dossier des pochettes de l'application (`coverDir()`), sinon `cdplat.db` dans ce dossier
// (tests, diagnostic)
std::filesystem::path coverIndexFile(const std::filesystem::path& imagesDir);

class CoverIndex {
public:
    // `file` : la base SQLite qui porte l'index ; vide : la base unique de l'utilisateur
    explicit CoverIndex(std::filesystem::path file = {});

    // Nom de base du fichier de cache (sans extension), ou vide
    std::string lookup(const std::string& key) const;
    // Inscrit ou remplace ; false : nom refusé ou fichier non écrit
    bool record(const std::string& key, const std::string& baseName);
    // Nom de base sûr : lettres, chiffres, « - » et « _ »
    static bool validBaseName(const std::string& name);

    const std::filesystem::path& file() const { return file_; }

    // Ferme les connexions du processus (arrêt du programme, tests qui effacent leur dossier) ;
    // elles se rouvrent à la demande
    static void closeAll();

private:
    std::filesystem::path file_;
};

} // namespace cdp
