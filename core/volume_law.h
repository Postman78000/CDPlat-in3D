#pragma once

// Loi entre la position d'un volume (0 à 100) et le gain linéaire, commune au
// tuner et au lecteur USB (cahier du lecteur USB, EF-VOL-06)

#include <algorithm>
#include <cmath>

namespace cdp {

// 100 : gain 1 exactement ; 1 à 99 : de -59,4 à -0,6 dB ; 0 ou muet : silence
inline float volumeGain(int volume, bool muted) {
    if (muted || volume <= 0) {
        return 0.0f;
    }
    if (volume >= 100) {
        return 1.0f;   // exactement : 0.6f * 100 n'est pas 60 en virgule flottante
    }
    const float db = -60.0f + 0.6f * static_cast<float>(std::min(volume, 100));
    return std::pow(10.0f, db / 20.0f);
}

} // namespace cdp
