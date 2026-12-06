#pragma once

// Loi entre la position d'un volume (0 à 100) et le gain linéaire, commune au
// tuner et au lecteur USB (cahier du lecteur USB, EF-VOL-06)

#include <algorithm>
#include <cmath>

namespace cdp {

// Courbe perceptive quadratique : gain = (v / 100)². 100 : gain 1 exactement (niveau maximal,
// sans amplification donc sans saturation) ; 50 : -12 dB ; 10 : -40 dB ; 0 ou muet : silence.
// L'ancienne loi (-60 dB à 0 dB linéaire en dB) mettait le milieu de course à -30 dB, d'où un
// son trop faible sur presque toute la course du curseur.
inline float volumeGain(int volume, bool muted) {
    if (muted || volume <= 0) {
        return 0.0f;
    }
    if (volume >= 100) {
        return 1.0f;
    }
    const float x = static_cast<float>(volume) / 100.0f;
    return x * x;
}

} // namespace cdp
