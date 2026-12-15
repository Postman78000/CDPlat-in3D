#pragma once

// Image RGBA en mémoire et rectangle entier : socle de l'interface 2D en framebuffer (issue #34).
// Aucune dépendance au GPU, à SDL ni au système : testable sur tout poste.

#include <algorithm>
#include <cstdint>
#include <vector>

namespace fb2d {

struct IRect {
    int x{0}, y{0}, w{0}, h{0};

    bool empty() const { return w <= 0 || h <= 0; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    IRect intersect(const IRect& o) const {
        const int x0 = std::max(x, o.x), y0 = std::max(y, o.y);
        const int x1 = std::min(right(), o.right()), y1 = std::min(bottom(), o.bottom());
        return x1 > x0 && y1 > y0 ? IRect{x0, y0, x1 - x0, y1 - y0} : IRect{};
    }
    bool intersects(const IRect& o) const { return !intersect(o).empty(); }
    IRect unite(const IRect& o) const {
        if (empty()) {
            return o;
        }
        if (o.empty()) {
            return *this;
        }
        const int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
        return {x0, y0, std::max(right(), o.right()) - x0, std::max(bottom(), o.bottom()) - y0};
    }
    bool operator==(const IRect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

struct Image {
    int width{0};
    int height{0};
    std::vector<uint8_t> rgba;   // 4 octets par pixel, alpha non prémultiplié

    void resize(int w, int h) {
        width = w;
        height = h;
        rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    }
    bool empty() const { return width <= 0 || height <= 0; }
    uint8_t* at(int x, int y) { return rgba.data() + (static_cast<size_t>(y) * width + x) * 4; }
    const uint8_t* at(int x, int y) const { return rgba.data() + (static_cast<size_t>(y) * width + x) * 4; }
    IRect bounds() const { return {0, 0, width, height}; }
};

} // namespace fb2d
