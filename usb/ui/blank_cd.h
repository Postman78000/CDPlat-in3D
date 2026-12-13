#pragma once

// Image de remplacement du carrousel (issue #25) : le fond noir d'un boîtier de CD, sur lequel
// est posé un CD vierge. Une seule image pour tous les albums sans pochette ; chaque façade y
// écrit l'artiste et l'album. Calculée une fois, au premier appel

#include "usb_view.h"

#include <memory>

namespace cdpusb {

constexpr int kBlankCdSide = 512;

// Zones où écrire, en fraction du côté : l'artiste au-dessus du moyeu, l'album en dessous.
// Largeur utile centrée
constexpr float kBlankCdArtistY = 0.28f;
constexpr float kBlankCdAlbumY = 0.72f;
constexpr float kBlankCdTextWidth = 0.62f;
// Couleur de l'encre (feutre noir bleuté)
constexpr uint8_t kBlankCdInk[3] = {24, 26, 52};

std::shared_ptr<const CoverImage> blankCdImage();

} // namespace cdpusb
