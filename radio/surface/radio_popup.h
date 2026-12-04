#pragma once

// Disposition des popups du tuner (pays et décodeur AAC), partagée par le dessin
// et les contacts

#include "plugins/common/gles_core/ui_settings.h"
#include "gles_core/types.h"

#include <array>

namespace radio3d {

using cdp3d::Rect;

// Hauteur des panneaux au-dessus de la façade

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
inline int firstCountry(int count, int selected, int lines = kCountryLines) {
    const int first = selected - lines / 2;
    const int last = count - lines;
    return first < 0 || last < 0 ? 0 : (first > last ? last : first);
}

// Disposition des popups d'une façade : celle de la scène standard, ou, en scène compacte, celle
// d'un panneau posé sur le bloc afficheurs (EF-LAY-08)
struct PopupLayout {
    Rect countryPanel{kCountryPanel};
    Rect countryTitle{kCountryTitle};
    Rect decoderPanel{kDecoderPanel};
    Rect decoderText{kDecoderText};
    Rect decoderOk{kDecoderOk};
    int lines{kCountryLines};
    Rect lineFirst{countryLine(0)};
    float lineStep{41.5f};

    Rect line(int index) const {
        return {lineFirst.x, lineFirst.y + lineStep * static_cast<float>(index), lineFirst.w,
                lineFirst.h};
    }
};

// Panneau compact centré sur `display` (afficheur), sur toute la hauteur de la scène
inline PopupLayout compactPopups(const Rect& display, float sceneHeight) {
    PopupLayout p;
    const Rect panel{display.x, 12, display.w, sceneHeight - 24};
    p.countryPanel = panel;
    p.decoderPanel = panel;
    p.countryTitle = {panel.x + 16, panel.y + 8, panel.w - 32, 30};
    p.lines = 6;
    p.lineFirst = {panel.x + 16, panel.y + 42, panel.w - 32, 34};
    p.lineStep = 36;
    p.decoderText = {panel.x + 24, panel.y + 10, panel.w - 48, 180};
    p.decoderOk = {panel.x + panel.w / 2 - 70, panel.y + panel.h - 58, 140, 46};
    return p;
}

} // namespace radio3d
