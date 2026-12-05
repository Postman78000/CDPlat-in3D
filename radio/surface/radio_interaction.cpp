#include "plugins/common/gles_core/ui_settings.h"
#include "radio_interaction.h"

#include "radio_popup.h"
#include "radio_style.h"

#include <algorithm>
#include <cmath>

namespace radio3d {

namespace {

using Type = webradio::RadioInput::Type;

constexpr float kPi = 3.14159265358979f;

// Hauteur du dessus d'une commande au-dessus de la façade
float topOf(const Element& e) {
    switch (e.kind) {
        case Kind::PresetKey: return 7.0f;
        case Kind::Knob: return e.height;
        case Kind::Slider: return 8.0f;
        case Kind::RoundButton: return 12.0f;
        default: return 12.0f;
    }
}

webradio::RadioInput input(Type type, const std::string& text = {}, int index = 0) {
    return {type, text, index, false, false};
}

} // namespace

const Element* RadioInteraction::element(const std::string& id) const {
    return layout_.find(id);
}

bool RadioInteraction::fingerAngle(const Element& knob, Point screen,
                                   const SurfaceProjection& projection, float& degrees) const {
    // Même rayon que pour les contacts : la perspective et le parallaxe ne
    // faussent ni le sens ni l'amplitude
    const Point p = projection.toPlane(screen, topOf(knob));
    const float dx = p.x - knob.rect.cx();
    const float dy = p.y - knob.rect.cy();
    if (std::hypot(dx, dy) < knob.radius * kDeadZone) {
        return false;
    }
    degrees = std::atan2(dx, -dy) * 180.0f / kPi;
    return true;
}

std::string RadioInteraction::hitTest(Point screen, const webradio::RadioView& view,
                                      const SurfaceProjection& projection) const {
    if (view.search.visible) {
        const Point p = projection.toPlane(screen, cdp3d::sceneConstants().popupZ);
        const PopupLayout& popups = layout_.popups;
        if (popups.countryPanel.contains(p)) {
            for (int key = 0; key < kSearchKeys; ++key) {
                if (searchKey(popups, key).contains(p)) {
                    return std::string("cle:") + searchKeyName(key);
                }
            }
            return "panneau";
        }
    }
    const bool popup = view.countries.visible || view.decoder.visible;
    if (popup) {
        const Point p = projection.toPlane(screen, cdp3d::sceneConstants().popupZ);
        const PopupLayout& popups = layout_.popups;
        const Rect panel = view.countries.visible ? popups.countryPanel : popups.decoderPanel;
        if (panel.contains(p)) {
            if (view.decoder.visible) {
                return popups.decoderOk.contains(p) ? "ok" : "panneau";
            }
            const int count = static_cast<int>(view.countries.items.size());
            const int first = firstCountry(count, view.countries.selected, popups.lines);
            for (int line = 0; line < popups.lines && first + line < count; ++line) {
                if (popups.line(line).contains(p)) {
                    return "pays:" + std::to_string(first + line);
                }
            }
            return "panneau";
        }
    }
    for (const Element* control : layout_.controls()) {
        const float top = topOf(*control);
        if (control->round()) {
            const Point p = projection.toPlane(screen, top);
            if (std::hypot(p.x - control->rect.cx(), p.y - control->rect.cy()) <=
                control->radius) {
                return control->command;
            }
        } else if (projection.contains(control->rect, top, screen)) {
            return control->command;
        }
    }
    return {};
}

void RadioInteraction::pointerDown(Point screen, const webradio::RadioView& view,
                                   const SurfaceProjection& projection, Inputs& out) {
    if (active_) {
        return;   // un seul contact à la fois
    }
    const std::string target = hitTest(screen, view, projection);
    if (target.empty()) {
        return;
    }
    active_ = true;
    dragged_ = false;
    dragY_ = screen.y;
    dragRest_ = 0;
    list_ = target == "panneau" || target.rfind("pays:", 0) == 0;
    if (list_) {
        pressed_ = target;
        return;
    }
    for (const Element* control : layout_.controls()) {
        if (control->command == target && control->kind == Kind::Knob) {
            // En veille ou sous la popup du décodeur, les boutons ne tournent pas
            const bool allowed = view.power && !view.decoder.visible &&
                                 !((view.countries.visible || view.search.visible) && target == "volume");
            knob_ = allowed ? control->id : std::string();
            pressed_.clear();
            turning_ = false;
            pending_ = 0;
            offset_ = 0;
            volume_ = static_cast<float>(view.volume);
            sentVolume_ = view.volume;
            angleKnown_ = fingerAngle(*control, screen, projection, lastAngle_);
            return;
        }
    }
    for (const Element* control : layout_.controls()) {
        if (control->command == target && control->kind == Kind::Slider) {
            // En veille ou sous une popup, le curseur est inerte
            const bool allowed = view.power && !view.decoder.visible && !view.countries.visible &&
                                 !view.search.visible;
            slider_ = allowed ? control->id : std::string();
            pressed_.clear();
            volume_ = static_cast<float>(view.volume);
            sentVolume_ = view.volume;
            if (allowed) {
                followSlider(screen, projection, out);
            }
            return;
        }
    }
    pressed_ = target;
    out.push_back(input(Type::PointerDown, target));
}

void RadioInteraction::followSlider(Point screen, const SurfaceProjection& projection, Inputs& out) {
    const Element* slider = element(slider_);
    if (!slider) {
        return;
    }
    // Rainure : la hauteur de la zone, moins une poignée à chaque bout ; sa largeur si la zone est
    // plus large que haute (Android)
    const float margin = 12.0f;
    const Point plane = projection.toPlane(screen, topOf(*slider));
    float wanted = 0;
    if (slider->rect.w > slider->rect.h) {
        const float left = slider->rect.x + margin;
        const float width = std::max(1.0f, slider->rect.w - 2 * margin);
        wanted = std::clamp((plane.x - left) * 100.0f / width, 0.0f, 100.0f);
    } else {
        const float top = slider->rect.y + margin;
        const float height = std::max(1.0f, slider->rect.h - 2 * margin);
        wanted = std::clamp((top + height - plane.y) * 100.0f / height, 0.0f, 100.0f);
    }
    const int rounded = static_cast<int>(std::lround(wanted));
    if (rounded != sentVolume_) {
        out.push_back(input(Type::VolumeDelta, "volume", rounded - sentVolume_));
        sentVolume_ = rounded;
    }
}

void RadioInteraction::turn(float degrees, Inputs& out) {
    const Element* knob = element(knob_);
    if (!knob) {
        return;
    }
    if (knob->command == "station") {
        offset_ += degrees;
        int notches = 0;
        while (offset_ >= kNotchDeg) {
            offset_ -= kNotchDeg;
            ++notches;
        }
        while (offset_ <= -kNotchDeg) {
            offset_ += kNotchDeg;
            --notches;
        }
        if (notches != 0) {
            out.push_back(input(Type::StationSteps, "station", notches));
        }
    } else {
        // Butées : l'excédent est ignoré, et revenir en arrière agit aussitôt
        volume_ = std::clamp(volume_ + degrees * 100.0f / radioStyle().volumeSweepDeg, 0.0f, 100.0f);
        const int rounded = static_cast<int>(std::lround(volume_));
        if (rounded != sentVolume_) {
            out.push_back(input(Type::VolumeDelta, "volume", rounded - sentVolume_));
            sentVolume_ = rounded;
        }
    }
}

void RadioInteraction::pointerMove(Point screen, const webradio::RadioView& view,
                                   const SurfaceProjection& projection, Inputs& out) {
    if (!active_) {
        return;
    }
    if (list_) {
        const float delta = dragY_ - screen.y;
        if (!dragged_ && std::abs(delta) < kDragStart) {
            return;
        }
        dragged_ = true;
        dragY_ = screen.y;
        dragRest_ += delta;
        const int lines = static_cast<int>(dragRest_ / radioStyle().lineHeight);
        if (lines != 0) {
            dragRest_ -= lines * radioStyle().lineHeight;
            out.push_back(input(Type::ListScroll, {}, lines));
        }
        return;
    }
    if (!slider_.empty()) {
        followSlider(screen, projection, out);
        return;
    }
    if (!knob_.empty()) {
        // Capture : le geste reste à ce bouton même si le doigt en sort
        const Element* knob = element(knob_);
        float angle = 0;
        if (!knob || !fingerAngle(*knob, screen, projection, angle)) {
            angleKnown_ = false;   // la mesure reprendra sans à-coup
            return;
        }
        if (!angleKnown_) {
            angleKnown_ = true;
            lastAngle_ = angle;
            return;
        }
        float delta = angle - lastAngle_;
        while (delta > 180) {
            delta -= 360;
        }
        while (delta <= -180) {
            delta += 360;
        }
        lastAngle_ = angle;
        if (!turning_) {
            pending_ += delta;
            if (std::abs(pending_) < radioStyle().knobStartDeg) {
                return;
            }
            turning_ = true;
            delta = pending_;
        }
        turn(delta, out);
        return;
    }
    // Une touche abandonnée en glissant ne s'actionne pas
    if (!pressed_.empty() && hitTest(screen, view, projection) != pressed_) {
        pressed_.clear();
        out.push_back(input(Type::PointerCancel));
    }
}

void RadioInteraction::pointerUp(Point screen, const webradio::RadioView& view,
                                 const SurfaceProjection& projection, Inputs& out) {
    if (!active_) {
        return;
    }
    if (list_) {
        if (!dragged_ && pressed_.rfind("pays:", 0) == 0 &&
            hitTest(screen, view, projection) == pressed_) {
            out.push_back(input(Type::ListSelect, {}, std::stoi(pressed_.substr(5))));
        }
    } else if (knob_.empty() && slider_.empty() && !pressed_.empty()) {
        out.push_back(input(Type::PointerUp, pressed_));
    }
    active_ = false;
    list_ = false;
    pressed_.clear();
    knob_.clear();
    slider_.clear();
    offset_ = 0;
}

void RadioInteraction::pointerCancel(Inputs& out) {
    if (active_ && !pressed_.empty() && !list_) {
        out.push_back(input(Type::PointerCancel));
    }
    active_ = false;
    list_ = false;
    pressed_.clear();
    knob_.clear();
    slider_.clear();
    offset_ = 0;
}

void RadioInteraction::wheel(Point screen, int direction, const webradio::RadioView& view,
                             const SurfaceProjection& projection, Inputs& out) const {
    if (direction == 0 || view.decoder.visible) {
        return;
    }
    const std::string target = hitTest(screen, view, projection);
    // Vers le haut : sens horaire
    const int turn = direction > 0 ? -1 : 1;
    if (target == "station") {
        out.push_back(input(Type::StationSteps, "station", turn));
    } else if (view.countries.visible || view.search.visible) {
        out.push_back(input(Type::ListScroll, {}, direction > 0 ? 1 : -1));
    } else {
        // Sur le bouton VOLUME comme ailleurs : pas de 2
        out.push_back(input(Type::VolumeDelta, "volume", 2 * turn));
    }
}

} // namespace radio3d
