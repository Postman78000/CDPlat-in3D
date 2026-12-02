#pragma once

// Réduction d'une pochette téléchargée à 512 x 512 au plus, sans la déformer, avant son
// enregistrement (EF-COV-04)

#include <string>

namespace cdpusb {

constexpr int kStoredCoverSide = 512;
constexpr size_t kMaxStoredCoverBytes = 8u * 1024 * 1024;   // limite du cache existant

// PNG ou JPEG plus grand que `maxSide` : décodé, réduit par moyenne de boîte puis recodé dans
// son format. Une autre image (WebP…) ou une image déjà assez petite est rendue telle quelle.
// Vide : image refusée (dimensions démesurées, illisible, trop lourde une fois réduite)
std::string reduceCoverBytes(const std::string& bytes, int maxSide = kStoredCoverSide);

} // namespace cdpusb
