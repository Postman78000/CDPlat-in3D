#pragma once

// Fichiers retenus par le scan, d'après leur extension (EF-FMT-01). WMA et DSD
// sont hors de la version 1 : ils sont ignorés. MP3, WAV et les formats d'Apple (AIFF/AIFC,
// M4A et M4B en AAC ou ALAC) sont acceptés

#include <filesystem>

namespace cdpusb {

bool isSupportedAudioFile(const std::filesystem::path& file);

} // namespace cdpusb
