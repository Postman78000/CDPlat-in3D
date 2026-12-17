#include "carrousel.h"

#include <algorithm>
#include <cmath>

namespace cdpstyle {

CarouselLayout CarouselLayout::forScreen(float width, float height) {
    CarouselLayout l;
    l.width = width;
    l.height = height;
    l.strip = std::min(width, height) * 0.16f;
    l.unit = std::min(width * (height > width ? 0.55f : 0.30f), (height - l.strip) * 0.55f);
    l.centerY = (height - l.strip) * 0.45f;
    l.closeWidth = l.strip * 1.6f;
    return l;
}

float CarouselLayout::x(float offset) const {
    const float turn = std::clamp(offset, -1.0f, 1.0f);
    return turn * unit * 0.82f + (offset - turn) * unit * 0.34f;
}

void CarouselTouch::press(float x, float y) {
    down_ = true;
    dragged_ = false;
    startX_ = lastX_ = x;
    startY_ = y;
}

std::vector<Command> CarouselTouch::move(const CarouselLayout& layout, float x, float y) {
    if (!down_) {
        return {};
    }
    dragged_ = dragged_ || std::hypot(x - startX_, y - startY_) > layout.unit * 0.06f;
    const float step = layout.unit * 0.35f;
    const int steps = static_cast<int>((lastX_ - x) / step);      // vers la gauche : album suivant
    if (steps == 0) {
        return {};
    }
    lastX_ -= static_cast<float>(steps) * step;
    return {Command{"fenetre.defiler", Phase::Tap, steps, {}}};
}

std::vector<Command> CarouselTouch::release(const CarouselLayout& layout, const Window& window, float x, float y) {
    const bool tap = down_ && !dragged_;
    down_ = false;
    if (!tap) {
        return {};
    }
    if (y >= layout.height - layout.strip) {
        if (x >= layout.width - layout.closeWidth) {
            return {Command{"fenetre.fermer", Phase::Tap, 0, {}}};
        }
        return {};
    }
    if (std::fabs(y - layout.centerY) > layout.unit / 2) {
        return {};
    }
    // La pochette la plus proche du doigt
    const float at = x - layout.width / 2;
    int best = -1;
    float distance = layout.unit / 2;
    for (int i = 0; i < static_cast<int>(window.items.size()); ++i) {
        const int offset = i - window.selected;
        const float away = std::fabs(at - layout.x(static_cast<float>(offset)));
        if (away < distance) {
            best = i;
            distance = offset == 0 ? 0.0f : away;     // la centrale passe devant ses voisines
        }
    }
    if (best < 0) {
        return {};
    }
    return {Command{"fenetre.choisir", Phase::Tap, best, {}}};
}

} // namespace cdpstyle
