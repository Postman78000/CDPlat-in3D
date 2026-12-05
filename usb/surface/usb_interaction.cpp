#include "usb_interaction.h"

#include <algorithm>
#include <cmath>

namespace usbsurf {

using cdpusb::UsbInput;
using cdpusb::UsbView;

float sliderKnobCenterY(const SliderLayout& s, int volume) {
    const float t = std::clamp(volume, 0, 100) / 100.0f;
    return s.groove.y + s.groove.h * (1.0f - t);
}

int volumeFromTravel(const SliderLayout& s, int startVolume, float deltaY) {
    // Vers le haut : le volume monte. La course du centre est la hauteur de la rainure
    const float change = -deltaY / std::max(1.0f, s.groove.h) * 100.0f;
    return std::clamp(static_cast<int>(std::lround(startVolume + change)), 0, 100);
}

bool UsbInteraction::commandEnabled(const std::string& command, const UsbView& view) const {
    if (command == "power") {
        return true;
    }
    if (!view.power) {
        return false;                    // en veille, seule la touche Marche répond
    }
    return view.button(command).enabled;
}

std::string UsbInteraction::hitTest(Point screen, const UsbView& view,
                                    const SurfaceProjection& projection) const {
    const SliderLayout& s = layout_.slider;
    if (s.present()) {
        // En veille, le curseur et la touche muet ne réagissent pas (EF-VOL-08)
        const bool onMute = s.hasMute() && projection.contains(s.mute, height::mute(), screen);
        const bool onZone = projection.contains(s.zone, height::slider(), screen);
        if (onMute || onZone) {
            return !view.power ? std::string() : onMute ? "mute" : "slider";
        }
    }
    for (const Element* e : layout_.controls()) {
        const float z = e->kind == Kind::ModeKey ? height::modeKey() : height::key();
        if (!e->command.empty() && projection.contains(e->rect, z, screen)) {
            return commandEnabled(e->command, view) ? e->command : std::string();
        }
    }
    if (const Element* lcd = layout_.first(Kind::Lcd)) {
        if (projection.contains(lcd->rect, 0, screen)) {
            return "lcd";
        }
    }
    return {};
}

void UsbInteraction::pointerDown(Point screen, const UsbView& view,
                                 const SurfaceProjection& projection, Inputs& out) {
    const std::string target = hitTest(screen, view, projection);
    if (target.empty()) {
        return;
    }
    // Appui long sur le nom d'une clé dans la liste des sources : sous-menu (P16)
    // et clic sur une ligne de la liste des sources ou de la navigation (une ligne : validée)
    if (target == "lcd" && view.screen != cdpusb::Screen::SourceSelect &&
        view.screen != cdpusb::Screen::Navigation && view.screen != cdpusb::Screen::Bluetooth) {
        return;
    }
    active_ = true;
    if (target == "slider") {
        if (!view.power) {
            active_ = false;
            return;                      // le curseur ne réagit pas en veille
        }
        const SliderLayout& s = layout_.slider;
        const Point plane = projection.toPlane(screen, height::slider());
        const float knobY = sliderKnobCenterY(s, view.volume);
        // Bouton rotatif : l'appui saisit toujours le bouton, sans saut de volume
        const bool onKnob = s.rotary || (std::abs(plane.y - knobY) <= s.knobHeight / 2 &&
                                         std::abs(plane.x - s.groove.cx()) <= s.knobWidth / 2);
        int volume = view.volume;
        if (!onKnob) {
            // Appui sur la rainure : 10 au plus vers le point touché (EF-VOL-03)
            const int wanted = volumeFromTravel(s, 100, plane.y - sliderKnobCenterY(s, 100));
            const int step = std::clamp(wanted - view.volume, -kGrooveStep, kGrooveStep);
            volume = std::clamp(view.volume + step, 0, 100);
            out.push_back({UsbInput::Type::Volume, "", volume});
        }
        sliderHeld_ = true;
        dragStartY_ = plane.y;
        dragStartVolume_ = volume;
        return;
    }
    pressed_ = target;
    out.push_back({UsbInput::Type::PointerDown, target, 0});
}

void UsbInteraction::pointerMove(Point screen, const UsbView& view,
                                 const SurfaceProjection& projection, Inputs& out) {
    if (!active_) {
        return;
    }
    if (sliderHeld_) {
        // Le contact reste saisi, même hors de la zone ; au-delà de la course, 0 ou 100
        const Point plane = projection.toPlane(screen, height::slider());
        const int volume =
            volumeFromTravel(layout_.slider, dragStartVolume_, plane.y - dragStartY_);
        if (volume != view.volume) {
            out.push_back({UsbInput::Type::Volume, "", volume});
        }
    }
}

void UsbInteraction::pointerUp(Point screen, const UsbView& view,
                               const SurfaceProjection& projection, Inputs& out) {
    if (!active_) {
        return;
    }
    if (sliderHeld_) {
        sliderHeld_ = false;
        active_ = false;
        return;
    }
    const std::string target = hitTest(screen, view, projection);
    const std::string pressed = pressed_;
    pressed_.clear();
    active_ = false;
    if (!pressed.empty()) {
        const bool same = target == pressed;
        // Sur l'afficheur, l'index dit quelle ligne est touchée : 0 la sélectionnée, n la n-ième
        // suivante, -1 ailleurs
        const int row = same && pressed == "lcd" ? lcdRow(projection.toPlane(screen, 0.0f)) : 0;
        out.push_back({same ? UsbInput::Type::PointerUp : UsbInput::Type::PointerCancel, pressed, row});
    }
}

int UsbInteraction::lcdRow(Point plane) const {
    const Element* lcd = layout_.first(Kind::Lcd);
    if (!lcd) {
        return -1;
    }
    const float selected = lcd->rect.y + layout_.lcd.text.y;
    if (std::abs(plane.y - selected) <= 3.5f * layout_.lcd.text.dot + 8.0f) {
        return 0;
    }
    // Les lignes suivantes, comme le rendu les pose : 22 unités d'écart sous le haut de la zone du bas
    const float first = lcd->rect.y + layout_.lcd.bottomZone.y + 12.0f;
    const float index = std::round((plane.y - first) / 22.0f);
    if (index >= 0 && index < 8 && std::abs(plane.y - (first + 22.0f * index)) <= 11.0f) {
        return static_cast<int>(index) + 1;
    }
    return -1;
}

void UsbInteraction::pointerCancel(Inputs& out) {
    if (!active_) {
        return;
    }
    if (!pressed_.empty()) {
        out.push_back({UsbInput::Type::PointerCancel, pressed_, 0});
    }
    pressed_.clear();
    sliderHeld_ = false;
    active_ = false;
}

void UsbInteraction::wheel(Point screen, int direction, const UsbView& view,
                           const SurfaceProjection& projection, Inputs& out) const {
    if (!view.power || direction == 0) {
        return;
    }
    const std::string target = hitTest(screen, view, projection);
    if (target == "slider" || target == "mute") {
        // Vers le haut : le volume monte
        out.push_back({UsbInput::Type::Wheel, "slider", direction > 0 ? kWheelStep : -kWheelStep});
    } else if (target == "lcd") {
        out.push_back({UsbInput::Type::Wheel, "lcd", direction > 0 ? 1 : -1});
    }
}

} // namespace usbsurf
