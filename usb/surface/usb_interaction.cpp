#include "usb_interaction.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace usbsurf {

using cdpusb::UsbInput;
using cdpusb::UsbView;

float sliderKnobCenterY(const SliderLayout& s, int volume) {
    const float t = std::clamp(volume, 0, 100) / 100.0f;
    return s.groove.y + s.groove.h * (1.0f - t);
}

float sliderKnobCenterX(const SliderLayout& s, int volume) {
    const float t = std::clamp(volume, 0, 100) / 100.0f;
    return s.groove.x + s.groove.w * t;
}

namespace {

// Position du centre de la poignée, et d'un point, le long de la rainure
float knobAlong(const SliderLayout& s, int volume) {
    return s.horizontal() ? sliderKnobCenterX(s, volume) : sliderKnobCenterY(s, volume);
}
float along(const SliderLayout& s, Point p) { return s.horizontal() ? p.x : p.y; }

} // namespace

int volumeFromTravel(const SliderLayout& s, int startVolume, float deltaY) {
    // Rainure verticale : vers le haut, le volume monte. Rainure horizontale (Android) : vers la
    // droite. La course du centre est la longueur de la rainure
    const float change = s.horizontal() ? deltaY / std::max(1.0f, s.groove.w) * 100.0f
                                        : -deltaY / std::max(1.0f, s.groove.h) * 100.0f;
    return std::clamp(static_cast<int>(std::lround(startVolume + change)), 0, 100);
}

bool UsbInteraction::queueCanScroll(const Element& queue, const UsbView& view, int scroll, int step) const {
    const int rows = std::max(1, queue.rows);
    const int total = static_cast<int>(view.upcoming.size());
    return step > 0 ? scroll + rows < total : scroll > 0;
}

bool UsbInteraction::commandEnabled(const std::string& command, const UsbView& view) const {
    if (command == "power") {
        return true;
    }
    if (!view.power) {
        // En veille, la touche Marche et les touches de choix d'appareil répondent (cahier §E1)
        return command.rfind("switch:", 0) == 0 && view.button(command).enabled;
    }
    return view.button(command).enabled;
}

std::string UsbInteraction::hitTest(Point screen, const UsbView& view,
                                    const SurfaceProjection& projection) const {
    // Le carrousel recouvre toute la façade
    if (view.power && view.screen == cdpusb::Screen::Carousel) {
        int left = 0, right = 0;
        for (const cdpusb::CarouselItemView& item : view.carousel.items) {
            left = std::max(left, -item.offset);
            right = std::max(right, item.offset);
        }
        return carouselHit(carouselGeometry(), screen, left, right);
    }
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
    // Liste des pistes suivantes (Android) : défile à la molette, à la souris et au doigt
    if (const Element* queue = layout_.first(Kind::Queue)) {
        if (view.power && projection.contains(queue->rect, 0, screen)) {
            return "queue";
        }
    }
    if (const Element* lcd = layout_.first(Kind::Lcd)) {
        if (projection.contains(lcd->rect, 0, screen)) {
            return "lcd";
        }
    }
    return {};
}

CarouselGeometry UsbInteraction::carouselGeometry() const {
    return hasCarouselArea_ ? usbsurf::carouselGeometry(carouselArea_) : usbsurf::carouselGeometry(layout_);
}

UsbInteraction::UsbInteraction(const FacadeLayout& layout) : layout_(layout) {
    clock_ = [] {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
}

// Le contenu suit le doigt : glisser vers la gauche amène l'album suivant
void UsbInteraction::carouselDrag(float x, Inputs& out) {
    const float step = carouselGeometry().side * 0.32f;
    carouselCarry_ += x - carouselLastX_;
    carouselLastX_ = x;
    while (step > 0 && std::abs(carouselCarry_) >= step) {
        const int delta = carouselCarry_ < 0 ? 1 : -1;
        carouselCarry_ += delta > 0 ? step : -step;
        carouselMoved_ = true;
        out.push_back({UsbInput::Type::Wheel, "carousel", delta});
    }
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
        view.screen != cdpusb::Screen::Navigation && view.screen != cdpusb::Screen::Bluetooth &&
        view.screen != cdpusb::Screen::NoKey) {
        return;
    }
    active_ = true;
    if (target.rfind("carousel", 0) == 0) {
        carouselHeld_ = true;
        carouselMoved_ = false;
        carouselLastX_ = screen.x;
        carouselCarry_ = 0;
        carouselSamples_.assign(1, Sample{clock_(), carouselLastX_});
        pressed_ = target;                // envoyé au relâchement s'il n'y a pas eu de glissement
        return;
    }
    if (target == "queue") {
        queueHeld_ = true;
        queueLastY_ = projection.toPlane(screen, 0.0f).y;
        queueCarry_ = 0;
        queueScroll_ = view.queueScroll;
        return;                           // le glissement fait défiler ; aucune commande n'est envoyée
    }
    if (target == "slider") {
        if (!view.power) {
            active_ = false;
            return;                      // le curseur ne réagit pas en veille
        }
        const SliderLayout& s = layout_.slider;
        const Point plane = projection.toPlane(screen, height::slider());
        const float knobY = knobAlong(s, view.volume);
        // Bouton rotatif : l'appui saisit toujours le bouton, sans saut de volume
        const bool onKnob =
            s.rotary || (s.horizontal() ? std::abs(plane.x - knobY) <= s.knobWidth / 2 &&
                                              std::abs(plane.y - s.groove.cy()) <= s.knobHeight / 2
                                        : std::abs(plane.y - knobY) <= s.knobHeight / 2 &&
                                              std::abs(plane.x - s.groove.cx()) <= s.knobWidth / 2);
        int volume = view.volume;
        if (!onKnob) {
            // Appui sur la rainure : 10 au plus vers le point touché (EF-VOL-03)
            const int wanted = volumeFromTravel(s, 100, along(s, plane) - knobAlong(s, 100));
            const int step = std::clamp(wanted - view.volume, -kGrooveStep, kGrooveStep);
            volume = std::clamp(view.volume + step, 0, 100);
            out.push_back({UsbInput::Type::Volume, "", volume});
        }
        sliderHeld_ = true;
        dragStartY_ = along(s, plane);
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
    if (carouselHeld_) {
        const float x = screen.x;
        const double at = clock_();
        carouselSamples_.push_back({at, x});
        // Seuls les 100 derniers millisecondes comptent pour la vitesse
        while (carouselSamples_.size() > 2 && at - carouselSamples_.front().at > 100) {
            carouselSamples_.erase(carouselSamples_.begin());
        }
        carouselDrag(x, out);
        return;
    }
    if (queueHeld_) {
        const Element* queue = layout_.first(Kind::Queue);
        const float rowHeight = queue ? queue->rect.h / std::max(1, queue->rows) : 0.0f;
        if (rowHeight > 0) {
            const float y = projection.toPlane(screen, 0.0f).y;
            queueCarry_ += y - queueLastY_;
            queueLastY_ = y;
            // Le contenu suit le doigt : glisser vers le haut fait descendre la liste
            while (std::abs(queueCarry_) >= rowHeight) {
                const int step = queueCarry_ < 0 ? 1 : -1;
                queueCarry_ += step > 0 ? rowHeight : -rowHeight;
                if (queueCanScroll(*queue, view, queueScroll_, step)) {
                    queueScroll_ += step;
                    out.push_back({UsbInput::Type::Wheel, "queue", step});
                }
            }
        }
        return;
    }
    if (sliderHeld_) {
        // Le contact reste saisi, même hors de la zone ; au-delà de la course, 0 ou 100
        const Point plane = projection.toPlane(screen, height::slider());
        const int volume =
            volumeFromTravel(layout_.slider, dragStartVolume_, along(layout_.slider, plane) - dragStartY_);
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
    if (carouselHeld_) {
        carouselHeld_ = false;
        active_ = false;
        const std::string pressed = pressed_;
        pressed_.clear();
        if (!carouselMoved_ && hitTest(screen, view, projection) == pressed) {
            out.push_back({UsbInput::Type::PointerDown, pressed, 0});
            out.push_back({UsbInput::Type::PointerUp, pressed, 0});
        } else if (carouselMoved_ && carouselSamples_.size() >= 2) {
            // Lancer : la vitesse des derniers instants continue un moment, puis s'arrête sur un
            // album. Un doigt immobile avant le relâchement ne lance rien
            const UsbCarouselStyle& style = usbStyle().carousel;
            const Sample& first = carouselSamples_.front();
            const Sample& last = carouselSamples_.back();
            const double span = last.at - first.at;
            const bool recent = clock_() - last.at <= 60;
            if (span > 0 && recent && style.inertiaMax > 0) {
                const float speed = static_cast<float>((last.x - first.x) / span);   // unités par ms
                const float step = carouselGeometry().side * 0.32f;
                const float thrown = carouselCarry_ + speed * static_cast<float>(style.inertiaMs);
                const int count = std::min(style.inertiaMax, static_cast<int>(std::abs(thrown) / step));
                for (int i = 0; i < count; ++i) {
                    out.push_back({UsbInput::Type::Wheel, "carousel", thrown < 0 ? 1 : -1});
                }
            }
        }
        carouselSamples_.clear();
        return;
    }
    if (queueHeld_) {
        queueHeld_ = false;
        active_ = false;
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
    if (carouselHeld_) {
        pressed_.clear();                 // rien n'a été envoyé à l'appui
    }
    if (!pressed_.empty()) {
        out.push_back({UsbInput::Type::PointerCancel, pressed_, 0});
    }
    pressed_.clear();
    sliderHeld_ = false;
    queueHeld_ = false;
    carouselHeld_ = false;
    active_ = false;
}

void UsbInteraction::wheel(Point screen, int direction, const UsbView& view,
                           const SurfaceProjection& projection, Inputs& out) const {
    if (!view.power || direction == 0) {
        return;
    }
    const std::string target = hitTest(screen, view, projection);
    if (target.rfind("carousel", 0) == 0) {
        out.push_back({UsbInput::Type::Wheel, "carousel", direction > 0 ? 1 : -1});
        return;
    }
    if (target == "slider" || target == "mute") {
        // Vers le haut : le volume monte
        out.push_back({UsbInput::Type::Wheel, "slider", direction > 0 ? kWheelStep : -kWheelStep});
    } else if (target == "queue") {
        const int step = direction > 0 ? 1 : -1;
        if (queueCanScroll(*layout_.first(Kind::Queue), view, view.queueScroll, step)) {
            out.push_back({UsbInput::Type::Wheel, "queue", step});
        }
    } else if (target == "lcd") {
        out.push_back({UsbInput::Type::Wheel, "lcd", direction > 0 ? 1 : -1});
    }
}

} // namespace usbsurf
