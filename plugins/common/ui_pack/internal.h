#pragma once

// Outils internes de la bibliothèque du pack (non publics)

#include "plugins/common/ui_pack/ui_pack.h"

#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace cdpack::detail {

struct SourceFile {
    std::string path;              // chemin logique
    std::filesystem::path absolute;
};

// Fichiers du dossier source, triés par chemin logique ; sans `schemas/` ni `LISEZMOI.md` (EF-PCK-02)
// et sans fichiers cachés. Les liens ne sont pas suivis
std::vector<SourceFile> listSource(const std::filesystem::path& source, std::vector<std::string>& errors);

bool readFile(const std::filesystem::path& file, Bytes& out, std::string& error);

// UTF-8 vers chemin natif (Windows : étroit en UTF-8 invalide)
std::filesystem::path fromUtf8(const std::string& text);

// Phrase d'erreur : « fichier : /chemin = valeur ; attendu : ... »
std::string issue(const std::string& file, const std::string& pointer, const std::string& value,
                  const std::string& expected);

// `{nom}` d'un texte, triés, sans doublon
std::vector<std::string> placeholders(const std::string& text);

// Contrôles du manifeste et des messages, communs à la validation d'un dossier et à l'ouverture d'un pack.
// `files` : chemins logiques présents ; `messages` : documents `messages/<langue>.json` lus ;
// `entries` reçoit les points d'entrée valides
void checkLoaded(const nlohmann::json& manifest, const std::set<std::string>& files,
                 const std::map<std::string, nlohmann::json>& messages, Report& report,
                 std::vector<std::string>& entries);

} // namespace cdpack::detail
