#include "interaction.h"

namespace cdp3d {

using cdpui::UiInput;
using Type = cdpui::UiInput::Type;

namespace {

constexpr const char* kBtList = "bt_list";
// Fond d'une popup : il capte le contact sans rien déclencher
constexpr const char* kPanel = "popup_panel";

bool isPopupKey(const std::string& target) {
    return target.rfind("pin:", 0) == 0 || target.rfind("ir:", 0) == 0;
}

} // namespace

Interaction::Interaction(const SceneLayout& layout, const Scene3dConfig& config)
    : layout_(layout), shape_(config.buttonShape), popups_(layout) {}

std::string Interaction::hitTest(Point screen, const ViewState& view, const Camera& camera) const {
    const auto hits = [&](const Rect& rect, float z) {
        return quadContains(camera.projectRect(rect, z), screen);
    };

    // Popups, de la couche la plus haute à la plus basse : IR, code PIN, liste
    if (view.irVisible) {
        for (const PopupKey& key : popups_.ir.keys) {
            // VALIDER n'est actif qu'une fois l'apprentissage terminé
            if (hits(key.rect, kPopupZ + kPopupKeyHeight)) {
                return (key.id == "ir:validate" && !view.irDecision) ? kPanel : key.id;
            }
        }
        if (hits(popups_.ir.panel, kPopupZ)) {
            return kPanel;
        }
    }
    if (view.pinVisible) {
        for (const PopupKey& key : popups_.pin.keys) {
            if (hits(key.rect, kPopupZ + kPopupKeyHeight)) {
                return key.id;
            }
        }
        if (hits(popups_.pin.panel, kPopupZ)) {
            return kPanel;
        }
    }
    if (view.btVisible && hits(popups_.bt.panel, kPopupZ)) {
        return kBtList;
    }

    // Façade : mêmes noms de widgets que l'interface 2D
    if (hits(layout_.coverFrame, 0)) {
        return "cover_art";
    }
    for (const ButtonLayout& button : layout_.buttons) {
        if (hits(button.rect, shape_.height) || hits(button.rect, 0)) {
            return button.name;
        }
    }
    if (!view.lcdHidden && hits(layout_.lcdBottom, 0)) {
        return "lcd_bottom";
    }
    if (!view.lcdHidden && hits(layout_.lcdTop, 0)) {
        return "lcd_top";
    }
    if (hits(layout_.lcdFrame, 0)) {
        return "lcd_fond";
    }
    return std::string();
}

void Interaction::pointerDown(Point screen, const ViewState& view, const Camera& camera,
                              std::vector<UiInput>& out) {
    if (active_) {
        return;   // un seul contact à la fois
    }
    const std::string target = hitTest(screen, view, camera);
    active_ = true;
    kind_ = Kind::None;
    captured_ = target;
    pressed_.clear();
    if (target == kBtList) {
        kind_ = Kind::BtList;
        dragY_ = camera.unproject(screen, kPopupZ).y;
        dragRemainder_ = 0;
        dragMoved_ = false;
    } else if (isPopupKey(target)) {
        kind_ = Kind::PopupKey;
        pressed_ = target;
    } else if (!target.empty() && target != kPanel) {
        kind_ = Kind::Widget;
        if (layout_.button(target)) {
            pressed_ = target;
        }
        out.push_back(UiInput{Type::PointerDown, target, 0, false});
    }
}

void Interaction::pointerMove(Point screen, const Camera& camera, std::vector<UiInput>& out) {
    if (!active_ || kind_ != Kind::BtList) {
        return;
    }
    const float y = camera.unproject(screen, kPopupZ).y;
    dragRemainder_ += y - dragY_;
    dragY_ = y;
    const int steps = static_cast<int>(dragRemainder_ / popups_.bt.lineHeight);
    if (steps != 0) {
        dragRemainder_ -= static_cast<float>(steps) * popups_.bt.lineHeight;
        dragMoved_ = true;
        out.push_back(UiInput{Type::BtScroll, "", -steps, false});
    }
}

void Interaction::pointerUp(Point screen, const ViewState& view, const Camera& camera,
                            std::vector<UiInput>& out) {
    if (!active_) {
        return;
    }
    if (kind_ == Kind::Widget) {
        // Comme avec la capture du pointeur : le relâchement désigne le widget appuyé
        out.push_back(UiInput{Type::PointerUp, captured_, 0, false});
    } else if (kind_ == Kind::PopupKey) {
        // Une touche n'agit que si le relâchement a lieu sur elle
        if (hitTest(screen, view, camera) == captured_) {
            if (captured_.rfind("pin:", 0) == 0) {
                out.push_back(UiInput{Type::PinKey, captured_.substr(4), 0, false});
            } else {
                out.push_back(UiInput{captured_ == "ir:validate" ? Type::IrValidate
                                                                 : Type::IrCancel,
                                      "", 0, false});
            }
        }
    } else if (kind_ == Kind::BtList && !dragMoved_ && view.btVisible && !view.btLoading) {
        const Point on = camera.unproject(screen, kPopupZ);
        const int lines = static_cast<int>(popups_.bt.lines.size());
        const int count = static_cast<int>(view.btItems.size());
        for (int line = 0; line < lines; ++line) {
            if (popups_.bt.lines[static_cast<size_t>(line)].contains(on)) {
                const int index = firstVisibleItem(count, view.btSelected, lines) + line;
                if (index >= 0 && index < count) {
                    out.push_back(UiInput{Type::BtSelect, "", index, false});
                }
                break;
            }
        }
    }
    active_ = false;
    kind_ = Kind::None;
    pressed_.clear();
}

void Interaction::pointerCancel(std::vector<UiInput>& out) {
    if (active_ && kind_ == Kind::Widget) {
        out.push_back(UiInput{Type::PointerCancel, captured_, 0, false});
    }
    active_ = false;
    kind_ = Kind::None;
    pressed_.clear();
}

void Interaction::wheel(Point screen, int direction, const ViewState& view, const Camera& camera,
                        std::vector<UiInput>& out) const {
    if (direction != 0 && hitTest(screen, view, camera) == kBtList) {
        out.push_back(UiInput{Type::BtScroll, "", direction > 0 ? 1 : -1, false});
    }
}

} // namespace cdp3d
