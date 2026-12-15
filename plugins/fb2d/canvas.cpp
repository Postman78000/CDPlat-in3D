#include "canvas.h"

#include "gles_core/surface.h"

#include <cstring>

namespace fb2d {

void Canvas::copy(const Image& source, int x, int y, const IRect& clip) {
    const IRect area = IRect{x, y, source.width, source.height}.intersect(clip).intersect(bounds());
    if (area.empty()) {
        return;
    }
    for (int row = 0; row < area.h; ++row) {
        std::memcpy(image_.at(area.x, area.y + row), source.at(area.x - x, area.y + row - y),
                    static_cast<size_t>(area.w) * 4);
    }
    touch(area);
}

namespace {

// Mélange `count` pixels RGBA (source non prémultipliée) sur un fond opaque
void mix(uint8_t* target, const uint8_t* source, int count) {
    for (int i = 0; i < count; ++i, target += 4, source += 4) {
        const int a = source[3];
        if (a == 255) {
            std::memcpy(target, source, 4);
        } else if (a > 0) {
            for (int c = 0; c < 3; ++c) {
                target[c] = static_cast<uint8_t>((source[c] * a + target[c] * (255 - a) + 127) / 255);
            }
            target[3] = 255;
        }
    }
}

} // namespace

void Canvas::blend(const Image& source, int x, int y, const IRect& clip) {
    const IRect area = IRect{x, y, source.width, source.height}.intersect(clip).intersect(bounds());
    if (area.empty()) {
        return;
    }
    for (int row = 0; row < area.h; ++row) {
        mix(image_.at(area.x, area.y + row), source.at(area.x - x, area.y + row - y), area.w);
    }
    touch(area);
}

void Canvas::blend(const cdp3d::Surface& surface, int x, int y, const IRect& clip) {
    const IRect area = IRect{x, y, surface.width(), surface.height()}.intersect(clip).intersect(bounds());
    if (area.empty()) {
        return;
    }
    const std::vector<uint8_t>& pixels = surface.pixels();
    for (int row = 0; row < area.h; ++row) {
        const uint8_t* line = pixels.data() + (static_cast<size_t>(area.y + row - y) * surface.width() +
                                               (area.x - x)) * 4;
        mix(image_.at(area.x, area.y + row), line, area.w);
    }
    touch(area);
}

void Canvas::fill(const IRect& area, uint8_t r, uint8_t g, uint8_t b) {
    const IRect clipped = area.intersect(bounds());
    for (int row = 0; row < clipped.h; ++row) {
        uint8_t* p = image_.at(clipped.x, clipped.y + row);
        for (int i = 0; i < clipped.w; ++i, p += 4) {
            p[0] = r;
            p[1] = g;
            p[2] = b;
            p[3] = 255;
        }
    }
    touch(clipped);
}

} // namespace fb2d
