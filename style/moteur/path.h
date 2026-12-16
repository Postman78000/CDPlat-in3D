#pragma once

// Tracés SVG des icônes (M, L, H, V, A, Z, absolus ou relatifs) ramenés à des lignes brisées

#include "style/surface/canvas.h"

#include <string>
#include <vector>

namespace cdpstyle {

std::vector<std::vector<Point>> flattenPath(const std::string& path);

} // namespace cdpstyle
