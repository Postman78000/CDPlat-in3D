#pragma once

// Mise en page du lecteur de CD adaptée à l'écran : étendue à la proportion de l'écran (fitCdLayout)
// et disposition portrait (makeCdPortrait). Partagée par l'outil d'export des images 2D et par
// l'interface 2D, qui doivent calculer exactement les mêmes rectangles.

#include "scene_config.h"
#include "gles_core/layout_fit.h"

#include <algorithm>

namespace cdp3d {

// Étend la mise en page du lecteur de CD à la proportion de l'écran (plein écran, sans bandes) : les
// rangées s'écartent, rien n'est déformé. Même idée que le tuner et le lecteur USB (layout_fit.h).
inline void fitCdLayout(SceneLayout& layout, Scene3dConfig& config, SceneFormat target) {
    const SceneFormat base = config.format;
    std::vector<Rect*> items;
    for (ButtonLayout& button : layout.buttons) {
        items.push_back(&button.rect);
    }
    if (layout.slider.present) {
        items.push_back(&layout.slider.zone);
        items.push_back(&layout.slider.groove);
    }
    for (Rect* r : {&layout.lcdFrame, &layout.lcdTop, &layout.lcdBottom, &layout.equalizer,
                    &layout.coverFrame, &config.facadeShape.drawer}) {
        items.push_back(r);
    }
    // Trois rangées : sources, tiroir et volume en haut ; afficheurs au milieu (avec la touche
    // Bluetooth) ; touches de transport en bas. La première reste en haut, la dernière en bas, celle
    // du milieu au centre de l'espace gagné. Un élément posé dans un afficheur reste avec lui.
    const float extraX = std::max(0.0f, target.width - base.width);
    const float extraY = std::max(0.0f, target.height - base.height);
    const Rect middle = layout.lcdFrame;
    const Rect lcdBefore = layout.lcdTop;
    std::vector<float> shifts;
    for (const Rect* r : items) {
        const float cy = r->cy();
        shifts.push_back(extraY * (cy < middle.y ? 0.0f : cy <= middle.y + middle.h ? 0.5f : 1.0f));
    }
    for (size_t i = 0; i < items.size(); ++i) {
        items[i]->x += extraX / 2;
        items[i]->y += shifts[i];
    }
    // Le texte suit son afficheur ; les fenêtres restent au centre de la scène agrandie
    const float lcdDx = layout.lcdTop.x - lcdBefore.x, lcdDy = layout.lcdTop.y - lcdBefore.y;
    layout.msg1.x += lcdDx;
    layout.msg1.y += lcdDy;
    layout.msg2.x += lcdDx;
    layout.msg2.y += lcdDy;
    for (Rect* popup : {&layout.btPopup, &layout.irPopup}) {
        popup->x += extraX / 2;
        popup->y += extraY / 2;
    }
    for (Point& line : layout.btLines) {
        line.x += extraX / 2;
        line.y += extraY / 2;
    }
    config.format = {std::max(base.width, target.width), std::max(base.height, target.height)};
}

// Disposition portrait du lecteur de CD (600 x 1024), qui n'existe pas dans l'application : de haut en
// bas le tiroir, les trois sources, (Bluetooth, EQ, volume), l'afficheur, la pochette, puis deux rangées
// de touches. Les tailles de tous les éléments sont celles du paysage, seules les positions changent ;
// l'afficheur et l'analyseur sont rétrécis à la largeur utile.
inline void makeCdPortrait(SceneLayout& layout, Scene3dConfig& config) {
    constexpr float left = 40.0f, usable = 520.0f;
    const auto place = [&](const char* name, float x, float y) {
        for (ButtonLayout& button : layout.buttons) {
            if (button.name == name) {
                button.rect.x = x;
                button.rect.y = y;
            }
        }
    };
    config.format = {600.0f, 1024.0f};
    config.facadeShape.drawer = {left, config.facadeShape.drawer.y, usable, config.facadeShape.drawer.h};
    place("usb", left, 176);
    place("tuner", left + (usable - 106) / 2, 176);
    place("cd", left + usable - 106, 176);
    place("bluetooth", left, 246);
    place("eq", left + 80, 259);
    layout.slider.zone = {left + usable - 56, 238, 56, 96};
    layout.slider.groove = {layout.slider.zone.x + 25, 248, 6, 76};
    // Afficheur : même rapport interne qu'en paysage, largeur réduite
    const Rect oldFrame = layout.lcdFrame;
    const Rect oldEq = layout.equalizer;
    const float lcdY = 344;
    const float shrink = oldFrame.w - usable;
    layout.lcdFrame = {left, lcdY, usable, oldFrame.h};
    layout.lcdTop = {left, lcdY, usable, layout.lcdTop.h};
    layout.lcdBottom = {left, lcdY + layout.lcdTop.h, usable, layout.lcdBottom.h};
    layout.msg1 = {left + (layout.msg1.x - oldFrame.x), lcdY + (layout.msg1.y - oldFrame.y)};
    layout.msg2 = {left + (layout.msg2.x - oldFrame.x), lcdY + (layout.msg2.y - oldFrame.y)};
    layout.equalizer = {left + (oldEq.x - oldFrame.x), lcdY + (oldEq.y - oldFrame.y), oldEq.w - shrink, oldEq.h};
    layout.coverFrame.x = (600.0f - layout.coverFrame.w) / 2;
    layout.coverFrame.y = lcdY + oldFrame.h + 24;
    const float rowOne = layout.coverFrame.y + layout.coverFrame.h + 24;
    const float rowTwo = rowOne + 110;
    place("eject", left, rowOne);
    place("previous", left + 143, rowOne);
    place("play", left + 287, rowOne);
    place("next", left + 430, rowOne);
    place("stop", left, rowTwo);
    place("mute", left + 215, rowTwo);
    place("power", left + 430, rowTwo);
    // Fenêtres Bluetooth et télécommande : même hauteur, largeur réduite, centrées sous les sources
    const Rect oldBt = layout.btPopup;
    layout.btPopup = {left, 300, usable, oldBt.h};
    for (Point& line : layout.btLines) {
        line.x += layout.btPopup.x - oldBt.x;
        line.y += layout.btPopup.y - oldBt.y;
    }
    const Rect oldIr = layout.irPopup;
    const float irScale = usable / oldIr.w;
    layout.irPopup = {left, 300, usable, oldIr.h * irScale};
}

} // namespace cdp3d
