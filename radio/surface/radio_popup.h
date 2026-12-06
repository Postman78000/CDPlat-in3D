#pragma once

// Disposition des popups du tuner (pays et décodeur AAC), partagée par le dessin
// et les contacts

#include "plugins/common/gles_core/ui_settings.h"
#include "gles_core/types.h"

#include <array>
#include <string>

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
    // Recherche : ligne du résultat et clavier (13 colonnes, 4 rangées)
    Rect searchInfo{188, 134, 648, 40};
    Rect searchGrid{188, 184, 648, 324};

    Rect line(int index) const {
        return {lineFirst.x, lineFirst.y + lineStep * static_cast<float>(index), lineFirst.w,
                lineFirst.h};
    }
};

// Touches du clavier de recherche : A à Z, 0 à 9, espace, effacer, entrée, annuler
constexpr int kSearchColumns = 13;
constexpr int kSearchRows = 4;
constexpr int kSearchKeys = 40;

// Identifiant de la touche (« A », « 7 », « espace », « effacer », « entree », « annuler »)
inline std::string searchKeyName(int index) {
    if (index < 26) {
        return std::string(1, static_cast<char>('A' + index));
    }
    if (index < 36) {
        return std::string(1, static_cast<char>('0' + index - 26));
    }
    return index == 36 ? "espace" : index == 37 ? "effacer" : index == 38 ? "entree" : "annuler";
}

// Rectangle d'une touche : deux rangées de lettres, les chiffres et l'espace, puis effacer,
// annuler et entrée en largeur
inline Rect searchKey(const PopupLayout& p, int index) {
    const float w = p.searchGrid.w / kSearchColumns;
    const float h = p.searchGrid.h / kSearchRows;
    int row = 0;
    float column = 0;
    float span = 1;
    if (index < 13) {
        row = 0;
        column = static_cast<float>(index);
    } else if (index < 26) {
        row = 1;
        column = static_cast<float>(index - 13);
    } else if (index < 36) {
        row = 2;
        column = static_cast<float>(index - 26);
    } else if (index == 36) {
        row = 2;
        column = 10;
        span = 3;
    } else if (index == 37) {          // effacer : colonnes 0 à 3
        row = 3;
        span = 4;
    } else if (index == 39) {          // annuler : colonnes 4 à 7, ferme sans appliquer
        row = 3;
        column = 4;
        span = 4;
    } else {                           // entrée : colonnes 8 à 12
        row = 3;
        column = 8;
        span = 5;
    }
    return {p.searchGrid.x + column * w + 2, p.searchGrid.y + static_cast<float>(row) * h + 2,
            span * w - 4, h - 4};
}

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
    p.searchInfo = {panel.x + 16, panel.y + 40, panel.w - 32, 32};
    p.searchGrid = {panel.x + 16, panel.y + 76, panel.w - 32, panel.h - 76 - 8};
    return p;
}

// Popups déplacées de (dx, dy) : mise en page standard étendue à un écran plus large ou plus haut
inline PopupLayout shiftedPopups(PopupLayout p, float dx, float dy) {
    for (Rect* r : {&p.countryPanel, &p.countryTitle, &p.decoderPanel, &p.decoderText, &p.decoderOk,
                    &p.lineFirst, &p.searchInfo, &p.searchGrid}) {
        r->x += dx;
        r->y += dy;
    }
    return p;
}

// Panneau du format large d'Android (844 x 390 et ses extensions) : toute la scène, six lignes
inline PopupLayout widePopups(cdp3d::SceneFormat scene) {
    return compactPopups({16, 12, scene.width - 32, scene.height - 24}, scene.height);
}

// Panneau du format portrait (cahier Android, EF-AND-30) : toute la largeur de la scène, centré
// en hauteur ; le clavier de recherche garde ses 13 colonnes, en touches plus hautes que larges
inline PopupLayout portraitPopups(cdp3d::SceneFormat scene) {
    PopupLayout p;
    const float margin = 16;
    const float height = 600;
    const Rect panel{margin, (scene.height - height) / 2, scene.width - 2 * margin, height};
    p.countryPanel = panel;
    p.countryTitle = {panel.x + 16, panel.y + 12, panel.w - 32, 34};
    p.lines = 12;
    p.lineFirst = {panel.x + 16, panel.y + 54, panel.w - 32, 40};
    p.lineStep = 44;
    p.decoderPanel = {panel.x, panel.y + 100, panel.w, 400};
    p.decoderText = {panel.x + 20, panel.y + 118, panel.w - 40, 290};
    p.decoderOk = {panel.x + panel.w / 2 - 70, panel.y + 100 + 400 - 74, 140, 56};
    p.searchInfo = {panel.x + 16, panel.y + 54, panel.w - 32, 40};
    p.searchGrid = {panel.x + 16, panel.y + 104, panel.w - 32, panel.h - 104 - 16};
    return p;
}

} // namespace radio3d
