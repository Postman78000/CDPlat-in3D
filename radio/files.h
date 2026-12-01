#pragma once

#include <filesystem>
#include <string>

namespace webradio {

// false : fichier absent ou illisible
bool readFile(const std::filesystem::path& path, std::string& content);
// Écriture atomique : fichier temporaire puis renommage ; dossiers créés
bool writeFileAtomic(const std::filesystem::path& path, const std::string& content);

} // namespace webradio
