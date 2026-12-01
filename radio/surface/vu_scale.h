#pragma once

// Échelle des VU-mètres (§4.4), commune au dessin 3D et à la page 2D

#include <array>
#include <cstddef>

namespace radio3d {

constexpr std::array<double, 7> kVuMarks = {-20, -10, -5, -2, 0, 1, 3};
constexpr float kVuSweepDeg = 96.0f;     // débattement total

// Position de l'aiguille (0 : butée gauche à -20 ; 1 : +3), par paliers égaux
// entre les graduations
inline float vuFraction(double db) {
    if (db <= kVuMarks.front()) {
        return 0;
    }
    for (std::size_t i = 1; i < kVuMarks.size(); ++i) {
        if (db <= kVuMarks[i]) {
            const double part = (db - kVuMarks[i - 1]) / (kVuMarks[i] - kVuMarks[i - 1]);
            return static_cast<float>((static_cast<double>(i - 1) + part) /
                                      static_cast<double>(kVuMarks.size() - 1));
        }
    }
    return 1;
}
inline float vuAngle(double db) { return (vuFraction(db) - 0.5f) * kVuSweepDeg; }

// Pivot et longueur de l'aiguille, relatifs à la fenêtre de w x h
struct VuGeometry {
    float pivotX, pivotY, arcRadius, needle;
};
inline VuGeometry vuGeometry(float width, float height) {
    return {width / 2, height * 1.04f, height * 0.74f, height * 0.84f};
}

} // namespace radio3d
