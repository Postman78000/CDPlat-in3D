#include "usb_carousel.h"

#include "usb_style.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace usbsurf {

namespace {

constexpr float kPi = 3.14159265358979f;

// Nombre de caractères UTF-8 (points de code)
size_t codepoints(const std::string& text) {
    size_t count = 0;
    for (const unsigned char c : text) {
        count += (c & 0xC0) != 0x80 ? 1 : 0;
    }
    return count;
}

// Les `count` premiers points de code
std::string headOf(const std::string& text, size_t count) {
    size_t seen = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
            if (seen == count) {
                return text.substr(0, i);
            }
            ++seen;
        }
    }
    return text;
}

std::string trimmed(const std::string& text) {
    const size_t first = text.find_first_not_of(' ');
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(' ') - first + 1);
}

} // namespace

CarouselGeometry carouselGeometry(const Rect& area) {
    const UsbCarouselStyle& style = usbStyle().carousel;
    CarouselGeometry g;
    g.panel = area;
    g.side = std::min(area.h * style.sideByHeight, area.w * style.sideByWidth);
    g.center = {area.x + area.w * 0.5f, area.y + area.h * style.centerY};
    g.floorY = g.center.y + g.side * 0.5f;
    const float button = std::max(style.buttonMin, std::min(area.w, area.h) * style.buttonShare);
    const float margin = area.w * style.buttonMargin;
    g.previous = {area.x + margin, g.center.y - button / 2, button, button};
    g.next = {area.x + area.w - margin - button, g.center.y - button / 2, button, button};
    return g;
}

CarouselGeometry carouselGeometry(const FacadeLayout& layout) {
    return carouselGeometry(Rect{0, 0, static_cast<float>(layout.format.width), static_cast<float>(layout.format.height)});
}

Rect visibleArea(float scale, float offsetX, float offsetY, float windowWidth, float windowHeight) {
    if (scale <= 0) {
        return {0, 0, windowWidth, windowHeight};
    }
    return {-offsetX / scale, -offsetY / scale, windowWidth / scale, windowHeight / scale};
}

CarouselPose carouselPose(const CarouselGeometry& g, float offset) {
    CarouselPose pose;
    const float distance = std::abs(offset);
    const float sign = offset < 0 ? -1.0f : 1.0f;
    // Entre le centre et la première voisine, tout passe progressivement
    const float near = std::min(distance, 1.0f);
    const float beyond = std::max(distance - 1.0f, 0.0f);
    const UsbCarouselStyle& style = usbStyle().carousel;
    const float scale = std::pow(style.shrink, distance);
    pose.side = g.side * scale;
    const float shift = g.side * (style.firstGap * near + style.nextGap * beyond);
    pose.center = {g.center.x + sign * shift, g.center.y + (g.side - pose.side) * 0.12f};
    // À gauche, la face regarde vers la droite (vers le centre), et inversement
    pose.angleDeg = -sign * style.sideAngle * near;
    pose.shade = std::max(0.25f, 1.0f - style.darken * distance);
    pose.visibleWidth = pose.side * std::cos(pose.angleDeg * kPi / 180.0f);
    pose.order = -static_cast<int>(std::lround(distance * 100.0f));
    return pose;
}

std::string carouselHit(const CarouselGeometry& g, Point p, int left, int right) {
    if (!g.panel.contains(p)) {
        return {};
    }
    if (g.previous.contains(p)) {
        return "carousel:previous";
    }
    if (g.next.contains(p)) {
        return "carousel:next";
    }
    // De l'avant vers l'arrière : la pochette centrale recouvre ses voisines
    for (int distance = 0; distance <= kCarouselSide; ++distance) {
        for (const int sign : {-1, 1}) {
            const int offset = distance * sign;
            if ((offset < 0 && -offset > left) || (offset > 0 && offset > right) || (distance == 0 && sign > 0)) {
                continue;
            }
            const CarouselPose pose = carouselPose(g, static_cast<float>(offset));
            const Rect area{pose.center.x - pose.visibleWidth / 2, pose.center.y - pose.side / 2, pose.visibleWidth,
                            pose.side};
            if (area.contains(p)) {
                return "carousel:item:" + std::to_string(offset);
            }
        }
    }
    return "carousel";
}

std::vector<std::string> carouselTextLines(const std::string& text, size_t maxChars, size_t maxLines) {
    std::vector<std::string> lines;
    std::string rest = trimmed(text);
    if (maxChars == 0 || maxLines == 0) {
        return lines;
    }
    while (!rest.empty() && lines.size() < maxLines) {
        const bool last = lines.size() + 1 == maxLines;
        if (codepoints(rest) <= maxChars) {
            lines.push_back(rest);
            rest.clear();
            break;
        }
        if (last) {
            // La dernière ligne : tronquée avec « … », de préférence à un espace
            std::string cut = headOf(rest, maxChars - 1);
            const size_t space = cut.find_last_of(' ');
            if (space != std::string::npos && codepoints(cut.substr(0, space)) >= maxChars / 2) {
                cut = cut.substr(0, space);
            }
            lines.push_back(trimmed(cut) + "\xE2\x80\xA6");
            rest.clear();
            break;
        }
        const std::string head = headOf(rest, maxChars + 1);
        size_t space = head.find_last_of(' ');
        if (space == std::string::npos || space == 0) {
            // Un mot trop long : coupé net
            const std::string cut = headOf(rest, maxChars);
            lines.push_back(cut);
            rest = trimmed(rest.substr(cut.size()));
        } else {
            lines.push_back(trimmed(rest.substr(0, space)));
            rest = trimmed(rest.substr(space + 1));
        }
    }
    return lines;
}

} // namespace usbsurf
