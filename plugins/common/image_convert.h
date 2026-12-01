#pragma once

// Conversion des pochettes WebP, que le décodeur d'images du rendu 3D ne lit
// pas, en PNG

#include <string>

namespace cdpui {

// Plus grand côté d'une image convertie : au-delà, elle est réduite. Un PNG de
// cette taille reste sous la limite acceptée pour une pochette
constexpr int kMaxConvertedSide = 1024;

bool isWebp(const std::string& bytes);

// Contenu d'un fichier PNG, ou vide si le WebP est illisible (ou animé).
// Les proportions et la transparence sont conservées
std::string webpToPng(const std::string& bytes);

} // namespace cdpui
