#pragma once

// Cadrans dessinés par le programme : VU-mètres (§4.4), bande du cadran
// d'accord (§4.5) et logo généré (§4.9). Aucun fichier graphique

#include "radio/surface/radio_layout.h"
#include "radio/surface/vu_scale.h"
#include "gles_core/surface.h"
#include "radio/ui/radio_view.h"

#include <string>

namespace radio3d {

// Cadran crème, éclairé ou éteint
void drawVuFace(cdp3d::Surface& surface, cdp3d::TrueTypeFont& font, bool lit);

// Bande imprimée du cadran d'accord ; `current` : genre mis en valeur
void drawDialBand(cdp3d::Surface& surface, cdp3d::TrueTypeFont& font,
                  const DialLayout& dial, int stations, const std::vector<webradio::Zone>& zones,
                  const std::string& current, bool lit);

// Logo généré à partir du nom et des tags
void drawGeneratedLogo(cdp3d::Surface& surface, cdp3d::TrueTypeFont& font, Rgb accent,
                       const std::string& name, const std::string& tags);

// Icône Wi-Fi à quatre éléments (point et trois arcs)
void drawWifi(cdp3d::Surface& surface, float cx, float bottom, float size, int bars,
              cdp3d::Rgba lit, cdp3d::Rgba dark);

} // namespace radio3d
