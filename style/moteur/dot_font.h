#pragma once

// Police d'afficheur à points : des caractères de 5 points de large, d'un seul point
// d'épaisseur. Lettres latines, accents français et voisins

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cdpstyle {

constexpr int kDotColumns = 5;
// 2 rangées pour les accents, 7 pour la lettre (de kDotBody), 2 pour les jambages
constexpr int kDotRows = 11;
constexpr int kDotBody = 2;

// Une rangée par octet, bit 4 à gauche
using DotGlyph = std::array<uint8_t, kDotRows>;

// Faux si un caractère manque à la police : le texte est alors à écrire autrement
bool dotText(const std::string& utf8, std::vector<DotGlyph>& out);

} // namespace cdpstyle
