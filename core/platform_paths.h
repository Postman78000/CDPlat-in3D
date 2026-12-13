#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace cdp {

// Conversions chemin <-> UTF-8 (les chemins Windows sont en UTF-16)
std::string pathToUtf8(const std::filesystem::path& path);
std::filesystem::path pathFromUtf8(const std::string& utf8);

// Répertoire de cache unique de l'application, créé au besoin.
//  Linux   : $XDG_CACHE_HOME/cdplat-in3d, sinon $HOME/.cache/cdplat-in3d
//            (repli /tmp/cdplat-in3d)
//  Windows : %LOCALAPPDATA%\CDPlat-in3D\cache
std::filesystem::path cacheDir();
std::filesystem::path cacheFile(const std::string& name);

// Dossier des données de l'utilisateur, conservé à la désinstallation (issue #26) : la base
// unique, ses sauvegardes et les images des pochettes. Créé au besoin.
//  CDPLAT_IN3D_DATA_DIR          : remplace tout (tests, diagnostic)
//  CDPLAT_IN3D_STATE_DIR         : <état>/data (tests, Android : stockage privé de l'application)
//  Windows : %LOCALAPPDATA%\CDPlat-in3D\data
//  Linux   : $XDG_DATA_HOME/cdplat-in3d, sinon $HOME/.local/share/cdplat-in3d (repli /tmp)
std::filesystem::path dataDir();
// Le même chemin, sans créer le dossier (comparaisons)
std::filesystem::path dataDirPath();
// Base SQLite unique (CD, fichiers musicaux, webradios) : <dataDir>/cdplat.db
std::filesystem::path userDbFile();
// Images des pochettes, à côté de la base : <dataDir>/covers
std::filesystem::path coverDir();

// Réglages de l'utilisateur (ENF-12), non créé ici :
//  Linux   : $XDG_CONFIG_HOME/cdplat-in3d, sinon $HOME/.config/cdplat-in3d
//  Windows : %APPDATA%\CDPlat-in3D
std::filesystem::path settingsDir();

// Crée le répertoire de cache et vérifie qu'on peut y écrire. À appeler au
// démarrage, avant le moteur (l'identification d'un CD y lit et y écrit).
// false : `error` décrit la cause ; l'application peut continuer sans cache.
bool ensureCacheDir(std::string& error);

// Répertoire contenant l'exécutable courant (vide si indéterminable)
std::filesystem::path executableDir();

// ".so" ou ".dll"
const char* pluginExtension();

// Emplacements candidats, par ordre de préférence
std::vector<std::filesystem::path> pluginCandidates(const std::string& name);
std::vector<std::filesystem::path> webRootCandidates();

// Premier candidat existant (en chemin absolu), sinon le premier de la liste
std::filesystem::path findPlugin(const std::string& name);

// Linux : déplace ~/.cache/cdplayer/* et ./.cache/{musicbrainz_,cover_}* vers
// cacheDir() sans écraser les fichiers déjà présents. Sans effet sous Windows.
void migrateLegacyCaches();

// Déplace les fichiers réguliers de `from` (filtrés par préfixe, vide = tous)
// vers `to`, sans écraser. Retourne le nombre de fichiers déplacés.
int moveFiles(const std::filesystem::path& from, const std::filesystem::path& to,
              const std::string& prefix = std::string());

} // namespace cdp
