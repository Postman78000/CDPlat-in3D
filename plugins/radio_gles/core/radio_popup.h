#pragma once

// Disposition des popups du tuner (pays et décodeur AAC), partagée par le dessin
// et les contacts

#include "gles_core/types.h"

#include <array>

namespace radio3d {

using cdp3d::Rect;

// Hauteur des panneaux au-dessus de la façade
constexpr float kPopupZ = 60.0f;

constexpr int kCountryLines = 9;

constexpr Rect kCountryPanel{172, 80, 680, 440};
constexpr Rect kCountryTitle{188, 92, 648, 34};
constexpr Rect countryLine(int line) {
    return {188, 134 + 41.5f * static_cast<float>(line), 648, 40};
}

constexpr Rect kDecoderPanel{172, 110, 680, 380};
constexpr Rect kDecoderText{196, 128, 632, 268};
constexpr Rect kDecoderOk{442, 414, 140, 56};

// Première ligne affichée : la sélection reste au centre
inline int firstCountry(int count, int selected) {
    const int first = selected - kCountryLines / 2;
    const int last = count - kCountryLines;
    return first < 0 || last < 0 ? 0 : (first > last ? last : first);
}

} // namespace radio3d
