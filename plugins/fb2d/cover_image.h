#pragma once

// Pochette décodée (PNG ou JPEG) pour l'interface 2D : redimensionnée à la taille de son cadre,
// proportions conservées, centrée, le reste transparent.

#include "image.h"

#include <string>

namespace fb2d {

// Image vide si les octets ne se décodent pas ou si l'image est démesurée (elle vient du réseau)
Image decodeCover(const std::string& bytes, int width, int height);

} // namespace fb2d
