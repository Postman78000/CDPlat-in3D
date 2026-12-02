#pragma once

// Fichiers retenus par le scan, d'après leur extension (EF-FMT-01). WMA et DSD
// sont hors de la version 1 : ils sont ignorés

#include <filesystem>

namespace cdpusb {

bool isSupportedAudioFile(const std::filesystem::path& file);

} // namespace cdpusb
