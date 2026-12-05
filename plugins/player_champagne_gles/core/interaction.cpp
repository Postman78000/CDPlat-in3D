#include "plugins/common/gles_core/ui_settings.h"
#include "interaction.h"

namespace cdp3d {

using cdpui::UiInput;
using Type = cdpui::UiInput::Type;

namespace {

constexpr const char* kBtList = "bt_list";
constexpr const char* kSlider = "volume_slider";
// Hauteur de la poignée au-dessus de la façade
// Un appui sur la rainure déplace le volume de 10 au plus vers le point touché
constexpr int kGrooveStep = 10;
constexpr int kWheelStep = 2;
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
            if (hits(key.rect, cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight)) {
                return (key.id == "ir:validate" && !view.irDecision) ? kPanel : key.id;
            }
        }
        if (hits(popups_.ir.panel, cdp3d::sceneConstants().popupZ)) {
            return kPanel;
        }
    }
    if (view.pinVisible) {
        for (const PopupKey& key : popups_.pin.keys) {
            if (hits(key.rect, cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight)) {
                return key.id;
            }
        }
        if (hits(popups_.pin.panel, cdp3d::sceneConstants().popupZ)) {
            return kPanel;
        }
    }
    if (view.btVisible && hits(popups_.bt.panel, cdp3d::sceneConstants().popupZ)) {
        return kBtList;
    }

    // Façade : mêmes noms de widgets que l'interface 2D
    if (hits(layout_.coverFrame, 0)) {
        return "cover_art";
    }
    if (layout_.slider.present && hits(layout_.slider.zone, cdp3d::sceneConstants().sliderZ)) {
        return kSlider;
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
    if (target == kSlider) {
        if (!view.volumeEnabled) {
            active_ = false;               // le curseur ne répond pas en veille
            return;
        }
        const VolumeSliderLayout& s = layout_.slider;
        const Point plane = camera.unproject(screen, cdp3d::sceneConstants().sliderZ);
        const float knobY = volumeKnobCenterY(s, view.volume);
        // Bouton rotatif : l'appui saisit toujours le bouton, sans saut de volume
        const bool onKnob = s.rotary || (std::abs(plane.y - knobY) <= s.knobHeight / 2 &&
                                         std::abs(plane.x - s.groove.cx()) <= s.knobWidth / 2);
        int volume = view.volume;
        if (!onKnob) {
            const int wanted = volumeFromTravel(s, 100, plane.y - volumeKnobCenterY(s, 100));
            volume = std::clamp(view.volume + std::clamp(wanted - view.volume, -kGrooveStep, kGrooveStep),
                                0, 100);
            out.push_back(UiInput{Type::Volume, "", volume, false});
        }
        kind_ = Kind::Slider;
        sliderStartY_ = plane.y;
        sliderStartVolume_ = volume;
        sliderLast_ = volume;
    } else if (target == kBtList) {
        kind_ = Kind::BtList;
        dragY_ = camera.unproject(screen, cdp3d::sceneConstants().popupZ).y;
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
    if (active_ && kind_ == Kind::Slider) {
        // Le contact reste saisi, même hors de la zone ; au-delà de la course, 0 ou 100
        const float y = camera.unproject(screen, cdp3d::sceneConstants().sliderZ).y;
        const int volume = volumeFromTravel(layout_.slider, sliderStartVolume_, y - sliderStartY_);
        if (volume != sliderLast_) {
            sliderLast_ = volume;
            out.push_back(UiInput{Type::Volume, "", volume, false});
        }
        return;
    }
    if (!active_ || kind_ != Kind::BtList) {
        return;
    }
    const float y = camera.unproject(screen, cdp3d::sceneConstants().popupZ).y;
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
        const Point on = camera.unproject(screen, cdp3d::sceneConstants().popupZ);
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
    if (direction == 0) {
        return;
    }
    const std::string target = hitTest(screen, view, camera);
    if (target == kBtList) {
        out.push_back(UiInput{Type::BtScroll, "", direction > 0 ? 1 : -1, false});
    } else if ((target == kSlider || target == "mute") && view.volumeEnabled) {
        // Vers le haut : le volume monte
        out.push_back(UiInput{Type::VolumeStep, "", direction > 0 ? -kWheelStep : kWheelStep, false});
    }
}

} // namespace cdp3d
