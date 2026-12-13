#pragma once

// Réduction d'une pochette téléchargée à 512 x 512 au plus, sans la déformer, avant son
// enregistrement (EF-COV-04)

#include <string>

namespace cdpusb {

constexpr int kStoredCoverSide = 512;
constexpr size_t kMaxStoredCoverBytes = 8u * 1024 * 1024;   // limite du cache existant

// Déclinaisons gardées dans le cache pour chaque pochette : la plus petite qui couvre la taille
// affichée est chargée, jamais agrandie. 512 est l'image de référence (nom sans suffixe)
constexpr int kCoverSides[] = {128, 256, 512};
// Plus petit côté de `kCoverSides` d'au moins `displayPixels` ; 512 au plus
int coverSideFor(int displayPixels);
// Nom de base (sans extension) de la déclinaison : « cover_x » pour 512, « cover_x_128 » sinon
std::string coverVariantName(const std::string& cacheName, int side);

// PNG ou JPEG plus grand que `maxSide` : décodé, réduit par moyenne de boîte puis recodé en PNG. Une autre image (WebP…) ou une image déjà assez petite est rendue telle quelle.
// Vide : image refusée (dimensions démesurées, illisible, trop lourde une fois réduite)
std::string reduceCoverBytes(const std::string& bytes, int maxSide = kStoredCoverSide);

} // namespace cdpusb
