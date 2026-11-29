#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace cdp {

// Conversions chemin <-> UTF-8 (les chemins Windows sont en UTF-16)
std::string pathToUtf8(const std::filesystem::path& path);
std::filesystem::path pathFromUtf8(const std::string& utf8);

// Répertoire de cache unique de l'application, créé au besoin.
//  Linux   : $XDG_CACHE_HOME/interface-lcd, sinon $HOME/.cache/interface-lcd
//            (repli /tmp/interface-lcd)
//  Windows : %LOCALAPPDATA%\InterfaceLCD\cache
std::filesystem::path cacheDir();
std::filesystem::path cacheFile(const std::string& name);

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
