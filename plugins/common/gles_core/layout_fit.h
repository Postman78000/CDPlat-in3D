#pragma once

// Adaptation d'une mise en page à un écran de proportion quelconque (Android, cahier EF-AND-28).
//
// Une mise en page est dessinée pour un format de base (1024 x 600, 600 x 1024, 1920 x 300). Pour
// occuper tout l'écran, la scène prend la proportion de l'écran : on agrandit le format de base dans
// une seule direction (fitFormat), puis les éléments sont déplacés sans jamais être déformés :
//   - hauteur en plus : les rangées s'écartent régulièrement, la première restant en haut et la
//     dernière en bas ; un élément posé dans une plaque ou un afficheur reste avec lui ;
//   - largeur en plus : la mise en page est centrée, le châssis garde les marges ;
//   - les vis suivent le coin le plus proche.
// Touches, afficheurs et plaques gardent donc leur taille et leur proportion ; l'agrandissement vers
// l'écran vient du facteur d'échelle de la fenêtre. Aucun élément ne peut en recouvrir un autre :
// les écarts ne font que croître.

#include "types.h"

#include <algorithm>
#include <vector>

namespace cdp3d {

struct FitItem {
    Rect* rect{nullptr};
    bool container{false};   // plaque, afficheur : emporte les éléments qu'il contient
    bool corner{false};      // vis : suit le coin de la scène le plus proche
};

// Format de même proportion que l'écran (`aspect` = largeur / hauteur), obtenu en agrandissant
// `base` dans une seule direction
inline SceneFormat fitFormat(SceneFormat base, float aspect) {
    if (!(aspect > 0.0f)) {
        return base;
    }
    return aspect >= base.width / base.height ? SceneFormat{base.height * aspect, base.height}
                                              : SceneFormat{base.width, base.width / aspect};
}

namespace detail {

inline bool fitInside(const Rect& inner, const Rect& outer) {
    constexpr float tolerance = 0.5f;
    return inner.x >= outer.x - tolerance && inner.y >= outer.y - tolerance &&
           inner.x + inner.w <= outer.x + outer.w + tolerance &&
           inner.y + inner.h <= outer.y + outer.h + tolerance;
}

} // namespace detail

// Déplace les éléments de `base` vers `target` (jamais plus petit que `base`)
inline void fitLayout(std::vector<FitItem>& items, SceneFormat base, SceneFormat target) {
    const float extraX = std::max(0.0f, target.width - base.width);
    const float extraY = std::max(0.0f, target.height - base.height);
    if (extraX <= 0.0f && extraY <= 0.0f) {
        return;
    }
    const size_t count = items.size();

    // Élément posé dans un conteneur : le plus grand conteneur qui l'enveloppe
    std::vector<int> parent(count, -1);
    for (size_t i = 0; i < count; ++i) {
        if (items[i].corner) {
            continue;
        }
        float best = 0.0f;
        for (size_t j = 0; j < count; ++j) {
            if (j == i || !items[j].container || items[j].corner) {
                continue;
            }
            const float area = items[j].rect->w * items[j].rect->h;
            if (area > items[i].rect->w * items[i].rect->h && area > best &&
                detail::fitInside(*items[i].rect, *items[j].rect)) {
                best = area;
                parent[i] = static_cast<int>(j);
            }
        }
    }
    const auto root = [&](size_t i) {
        while (parent[i] >= 0) {
            i = static_cast<size_t>(parent[i]);
        }
        return i;
    };

    // Rangées : éléments de premier niveau regroupés par recouvrement vertical
    std::vector<size_t> tops;
    for (size_t i = 0; i < count; ++i) {
        if (!items[i].corner && parent[i] < 0) {
            tops.push_back(i);
        }
    }
    std::sort(tops.begin(), tops.end(),
              [&](size_t a, size_t b) { return items[a].rect->y < items[b].rect->y; });
    std::vector<int> bandOf(count, 0);
    int bands = 0;
    float bandBottom = 0.0f;
    for (size_t k = 0; k < tops.size(); ++k) {
        const Rect& r = *items[tops[k]].rect;
        if (k == 0 || r.y >= bandBottom) {
            ++bands;
            bandBottom = r.y + r.h;
        } else {
            bandBottom = std::max(bandBottom, r.y + r.h);
        }
        bandOf[tops[k]] = bands - 1;
    }

    for (size_t i = 0; i < count; ++i) {
        Rect& r = *items[i].rect;
        float shiftX = 0.0f;
        float shiftY = 0.0f;
        if (items[i].corner) {
            shiftX = r.cx() > base.width / 2 ? extraX : 0.0f;
            shiftY = r.cy() > base.height / 2 ? extraY : 0.0f;
        } else {
            shiftX = extraX / 2;
            const int band = bandOf[root(i)];
            shiftY = bands > 1 ? extraY * static_cast<float>(band) / static_cast<float>(bands - 1)
                               : extraY / 2;
        }
        r.x += shiftX;
        r.y += shiftY;
    }
}

} // namespace cdp3d
