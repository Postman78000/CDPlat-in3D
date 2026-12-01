#pragma once

// Cadrans dessinés par le programme : VU-mètres (§4.4), bande du cadran
// d'accord (§4.5) et logo généré (§4.9). Aucun fichier graphique

#include "radio_layout.h"
#include "gles_core/surface.h"
#include "radio/ui/radio_view.h"

#include <string>

namespace radio3d {

// Position de l'aiguille (0 : butée gauche à -20 ; 1 : +3), par paliers égaux
// entre les graduations -20, -10, -5, -2, 0, +1 et +3
float vuFraction(double db);
constexpr float kVuSweepDeg = 96.0f;     // débattement total
inline float vuAngle(double db) { return (vuFraction(db) - 0.5f) * kVuSweepDeg; }
// Pivot et longueur de l'aiguille, relatifs à la fenêtre de w x h
struct VuGeometry {
    float pivotX, pivotY, arcRadius, needle;
};
VuGeometry vuGeometry(float width, float height);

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
