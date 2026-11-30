#pragma once

// Disposition interne des trois popups, partagée par le dessin et les contacts.
// Mêmes calculs que l'interface 2D (app.js). Coordonnées de ressources.json.

#include "scene_config.h"

#include <string>
#include <vector>

namespace cdp3d {

// Hauteurs des panneaux et de leurs touches au-dessus de la façade
constexpr float kPopupZ = 60.0f;
constexpr float kPopupDepth = 12.0f;
constexpr float kPopupKeyHeight = 8.0f;

struct PopupKey {
    std::string id;       // "pin:0".."pin:9", "pin:EFF", "pin:OK", "ir:validate", "ir:cancel"
    std::string label;
    Rect rect;
};

struct BtPopupLayout {
    Rect panel;
    std::vector<Rect> lines;
    float lineHeight{0};
};

struct PinPopupLayout {
    Rect panel;
    Rect title;
    Rect digits;
    std::vector<PopupKey> keys;
};

struct IrPopupLayout {
    Rect panel;
    std::vector<Rect> rows;      // titre, question, état
    std::vector<PopupKey> keys;  // VALIDER puis ANNULER
};

struct PopupLayouts {
    BtPopupLayout bt;
    PinPopupLayout pin;
    IrPopupLayout ir;

    explicit PopupLayouts(const SceneLayout& layout);
};

} // namespace cdp3d
