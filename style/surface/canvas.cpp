#include "canvas.h"

#include <cmath>
#include <cstring>

namespace cdpstyle {
namespace {

constexpr float kPi = 3.14159265358979f;

float clamp01(float v) {
    return std::clamp(v, 0.0f, 1.0f);
}

Color mixColors(Color a, Color b, float t) {
    auto channel = [t](uint8_t from, uint8_t to) {
        return static_cast<uint8_t>(std::lround(from + (to - from) * t));
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
}

// Distance signée au bord d'un rectangle arrondi : négative à l'intérieur
float roundedDistance(const Box& box, float radius, float px, float py) {
    const float halfW = box.w / 2, halfH = box.h / 2;
    const float r = std::max(0.0f, std::min({radius, halfW, halfH}));
    const float qx = std::fabs(px - box.x - halfW) - halfW + r;
    const float qy = std::fabs(py - box.y - halfH) - halfH + r;
    return std::hypot(std::max(qx, 0.0f), std::max(qy, 0.0f)) + std::min(std::max(qx, qy), 0.0f) - r;
}

// Part couverte d'un pixel dont le centre est à `distance` du bord
float coverageOf(float distance) {
    return clamp01(0.5f - distance);
}

float segmentDistance(Point a, Point b, float px, float py) {
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float length = dx * dx + dy * dy;
    const float t = length > 0 ? clamp01(((px - a.x) * dx + (py - a.y) * dy) / length) : 0;
    return std::hypot(px - a.x - t * dx, py - a.y - t * dy);
}

Box grown(const Box& box, float by) {
    return {box.x - by, box.y - by, box.w + 2 * by, box.h + 2 * by};
}

// Colonnes d'une ligne situées à plus de `margin` de tous les bords : là, le calcul du bord est inutile
std::pair<int, int> interior(const Box& box, float radius, float margin, float py) {
    if (py < box.y + margin || py > box.y + box.h - margin) {
        return {0, 0};
    }
    const float side = std::max(margin, radius + 1);
    const int from = static_cast<int>(std::ceil(box.x + side));
    const int to = static_cast<int>(std::floor(box.x + box.w - side));
    return {from, std::max(from, to)};
}

// Empreinte FNV-1a des paramètres d'un tracé
struct Hash {
    uint64_t value{1469598103934665603ull};
    Hash& bytes(const void* data, size_t size) {
        const auto* p = static_cast<const unsigned char*>(data);
        size_t i = 0;
        for (; i + 8 <= size; i += 8) {     // par mots : les images sont grandes
            uint64_t word;
            std::memcpy(&word, p + i, 8);
            value = (value ^ word) * 1099511628211ull;
        }
        for (; i < size; ++i) {
            value = (value ^ p[i]) * 1099511628211ull;
        }
        return *this;
    }
    template <class T>
    Hash& add(const T& item) { return bytes(&item, sizeof item); }
    Hash& add(const Paint& paint) {
        add(static_cast<int>(paint.kind)).add(paint.color).add(paint.angle).add(paint.centerX).add(paint.centerY);
        for (const Stop& stop : paint.stops) {
            add(stop.at).add(stop.color);
        }
        return *this;
    }
};

} // namespace

Color Paint::at(const Box& box, float px, float py) const {
    if (kind == Kind::Solid || stops.empty()) {
        return color;
    }
    float t = 0;
    if (kind == Kind::Linear) {
        const float rad = angle * kPi / 180;
        const float dx = std::sin(rad), dy = -std::cos(rad);
        const float length = std::fabs(box.w * dx) + std::fabs(box.h * dy);
        if (length > 0) {
            t = ((px - box.x - box.w / 2) * dx + (py - box.y - box.h / 2) * dy) / length + 0.5f;
        }
    } else {
        // Jusqu'au coin le plus éloigné, comme le dégradé radial CSS par défaut
        const float cx = box.x + box.w * centerX, cy = box.y + box.h * centerY;
        const float far = std::hypot(std::max(cx - box.x, box.x + box.w - cx),
                                     std::max(cy - box.y, box.y + box.h - cy));
        t = far > 0 ? std::hypot(px - cx, py - cy) / far : 0;
    }
    if (t <= stops.front().at) {
        return stops.front().color;
    }
    for (size_t i = 1; i < stops.size(); ++i) {
        if (t <= stops[i].at) {
            const float span = stops[i].at - stops[i - 1].at;
            return mixColors(stops[i - 1].color, stops[i].color,
                             span > 0 ? (t - stops[i - 1].at) / span : 1);
        }
    }
    return stops.back().color;
}

void Canvas::resize(int width, int height) {
    image_.resize(width, height);
    clip_ = image_.bounds();
    dirty_ = {};
}

IRect Canvas::region(float x0, float y0, float x1, float y1) const {
    const int left = static_cast<int>(std::floor(x0)), top = static_cast<int>(std::floor(y0));
    const int right = static_cast<int>(std::ceil(x1)), bottom = static_cast<int>(std::ceil(y1));
    return IRect{left, top, right - left, bottom - top}.intersect(clip_);
}

// Source par-dessus, alpha non prémultiplié (la toile ou le calque peuvent être transparents)
void Canvas::blend(int x, int y, Color color, float coverage) {
    const int a = static_cast<int>(std::lround(color.a * clamp01(coverage)));
    if (a <= 0) {
        return;
    }
    uint8_t* p = image_.at(x, y);
    const uint8_t source[3] = {color.r, color.g, color.b};
    if (a >= 255) {
        for (int c = 0; c < 3; ++c) {
            p[c] = source[c];
        }
        p[3] = 255;
        return;
    }
    const int below = p[3] * (255 - a) / 255;
    const int out = a + below;
    for (int c = 0; c < 3; ++c) {
        p[c] = static_cast<uint8_t>((source[c] * a + p[c] * below + out / 2) / out);
    }
    p[3] = static_cast<uint8_t>(out);
}

void Canvas::clear(Color color) {
    for (int y = clip_.y; y < clip_.bottom(); ++y) {
        uint8_t* p = image_.at(clip_.x, y);
        for (int x = 0; x < clip_.w; ++x, p += 4) {
            p[0] = color.r;
            p[1] = color.g;
            p[2] = color.b;
            p[3] = color.a;
        }
    }
    dirty_ = dirty_.unite(clip_);
}

void Canvas::fill(const Box& box, const Paint& paint, float radius) {
    const IRect area = region(box.x, box.y, box.x + box.w, box.y + box.h);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(1).add(box).add(radius).add(paint).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        const float py = y + 0.5f;
        const auto [from, to] = interior(box, radius, 1, py);
        for (int x = area.x; x < area.right(); ++x) {
            const float px = x + 0.5f;
            const float coverage = x >= from && x < to ? 1 : coverageOf(roundedDistance(box, radius, px, py));
            if (coverage > 0) {
                blend(x, y, paint.at(box, px, py), coverage);
            }
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::stroke(const Box& box, const Paint& paint, float width, float radius) {
    const IRect area = region(box.x, box.y, box.x + box.w, box.y + box.h);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(2).add(box).add(radius).add(width).add(paint).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        for (int x = area.x; x < area.right(); ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            const float d = roundedDistance(box, radius, px, py);
            const float coverage = coverageOf(d) - coverageOf(d + width);   // bande intérieure
            if (coverage > 0) {
                blend(x, y, paint.at(box, px, py), coverage);
            }
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::shadow(const Box& box, const Shadow& s, float radius) {
    // Flou gaussien approché par la distance au bord ; écart type : la moitié du rayon de flou CSS
    const float sigma = std::max(0.3f, s.blur / 2);
    auto soft = [sigma](float distance) { return 0.5f * std::erfc(distance / (sigma * 1.41421356f)); };
    Box shape = grown(box, s.inset ? -s.spread : s.spread);
    shape.x += s.x;
    shape.y += s.y;
    const float shapeRadius = std::max(0.0f, radius + (s.inset ? -s.spread : s.spread));
    const Box limits = s.inset ? box : grown(shape, 2 * sigma + 1);
    const IRect area = region(limits.x, limits.y, limits.x + limits.w, limits.y + limits.h);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(3).add(box).add(radius).add(s.x).add(s.y).add(s.blur).add(s.spread).add(s.color).add(s.inset).value});
        }
        return;
    }
    // Au cœur de la boîte, une ombre portée est cachée et une ombre interne ne porte plus
    const float margin = s.inset ? std::fabs(s.x) + std::fabs(s.y) + std::max(0.0f, s.spread) + 3 * sigma + 1 : 1;
    for (int y = area.y; y < area.bottom(); ++y) {
        const auto [from, to] = interior(box, radius, margin, y + 0.5f);
        for (int x = area.x; x < area.right(); ++x) {
            if (x >= from && x < to) {
                x = to - 1;
                continue;
            }
            const float px = x + 0.5f, py = y + 0.5f;
            const float inside = coverageOf(roundedDistance(box, radius, px, py));
            const float blurred = soft(roundedDistance(shape, shapeRadius, px, py));
            // Comme en CSS : l'ombre portée ne paraît pas sous la boîte
            const float coverage = s.inset ? inside * (1 - blurred) : blurred * (1 - inside);
            if (coverage > 0.002f) {
                blend(x, y, s.color, coverage);
            }
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::line(Point from, Point to, float width, Color color) {
    const float half = width / 2;
    const IRect area = region(std::min(from.x, to.x) - half - 1, std::min(from.y, to.y) - half - 1,
                              std::max(from.x, to.x) + half + 1, std::max(from.y, to.y) + half + 1);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(4).add(from).add(to).add(width).add(color).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        for (int x = area.x; x < area.right(); ++x) {
            blend(x, y, color, coverageOf(segmentDistance(from, to, x + 0.5f, y + 0.5f) - half));
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::ring(Point center, float radius, float width, Color color, std::vector<SavedPixel>* under) {
    const float outer = radius + width / 2 + 1, inner = radius - width / 2 - 1;
    const IRect area = region(center.x - outer, center.y - outer, center.x + outer, center.y + outer);
    if (record_ || area.empty()) {
        return;
    }
    const auto span = [&](int y, float dy, float from, float to) {
        const int first = std::max(area.x, static_cast<int>(std::floor(center.x + from)));
        const int last = std::min(area.right(), static_cast<int>(std::ceil(center.x + to)));
        for (int x = first; x < last; ++x) {
            const float distance = std::hypot(x + 0.5f - center.x, dy);
            const float coverage = coverageOf(std::fabs(distance - radius) - width / 2);
            if (coverage <= 0) {
                continue;
            }
            if (under) {
                const uint8_t* p = image_.at(x, y);
                under->push_back({x, y, {p[0], p[1], p[2], p[3]}});
            }
            blend(x, y, color, coverage);
        }
    };
    for (int y = area.y; y < area.bottom(); ++y) {
        const float dy = y + 0.5f - center.y;
        if (std::fabs(dy) >= outer) {
            continue;
        }
        const float far = std::sqrt(outer * outer - dy * dy);
        if (std::fabs(dy) < inner) {
            const float near = std::floor(std::sqrt(inner * inner - dy * dy));
            span(y, dy, -far, -near);
            span(y, dy, near, far);
        } else {
            span(y, dy, -far, far);
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::restore(std::vector<SavedPixel>& under) {
    for (auto it = under.rbegin(); it != under.rend(); ++it) {
        if (it->x < image_.width && it->y < image_.height) {
            std::copy(it->rgba, it->rgba + 4, image_.at(it->x, it->y));
        }
    }
    under.clear();
}

void Canvas::arc(Point center, float radius, float startDeg, float endDeg, float width, Color color) {
    const float half = width / 2, reach = radius + half + 1;
    const float span = std::clamp(endDeg - startDeg, 0.0f, 360.0f);
    auto onCircle = [&](float deg) {
        return Point{center.x + radius * std::cos(deg * kPi / 180), center.y + radius * std::sin(deg * kPi / 180)};
    };
    const Point first = onCircle(startDeg), last = onCircle(startDeg + span);
    const IRect area = region(center.x - reach, center.y - reach, center.x + reach, center.y + reach);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(5).add(center).add(radius).add(startDeg).add(endDeg).add(width).add(color).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        for (int x = area.x; x < area.right(); ++x) {
            const float px = x + 0.5f - center.x, py = y + 0.5f - center.y;
            float angle = std::fmod(std::atan2(py, px) * 180 / kPi - startDeg, 360.0f);
            if (angle < 0) {
                angle += 360;
            }
            const float distance = angle <= span
                ? std::fabs(std::hypot(px, py) - radius)
                : std::min(std::hypot(x + 0.5f - first.x, y + 0.5f - first.y),
                           std::hypot(x + 0.5f - last.x, y + 0.5f - last.y));
            blend(x, y, color, coverageOf(distance - half));
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::polygon(const std::vector<Point>& points, const Paint& paint) {
    if (points.size() < 3) {
        return;
    }
    Point low = points[0], high = points[0];
    for (const Point& p : points) {
        low = {std::min(low.x, p.x), std::min(low.y, p.y)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
    const Box box{low.x, low.y, high.x - low.x, high.y - low.y};
    const IRect area = region(low.x, low.y, high.x, high.y);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(6).add(paint).bytes(points.data(), points.size() * sizeof(Point)).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        for (int x = area.x; x < area.right(); ++x) {
            const float px = x + 0.5f, py = y + 0.5f;
            bool inside = false;
            float nearest = 1e9f;
            for (size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
                const Point a = points[i], b = points[j];
                if ((a.y > py) != (b.y > py) && px < (b.x - a.x) * (py - a.y) / (b.y - a.y) + a.x) {
                    inside = !inside;
                }
                nearest = std::min(nearest, segmentDistance(a, b, px, py));
            }
            const float coverage = coverageOf(inside ? -nearest : nearest);
            if (coverage > 0) {
                blend(x, y, paint.at(box, px, py), coverage);
            }
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::draw(const Image& source, const Box& box, float radius, float opacity, float rotationDeg) {
    if (source.empty() || box.w <= 0 || box.h <= 0) {
        return;
    }
    const float cx = box.x + box.w / 2, cy = box.y + box.h / 2;
    const float cos = std::cos(rotationDeg * kPi / 180), sin = std::sin(rotationDeg * kPi / 180);
    const float halfW = (std::fabs(box.w * cos) + std::fabs(box.h * sin)) / 2;
    const float halfH = (std::fabs(box.w * sin) + std::fabs(box.h * cos)) / 2;
    const IRect area = region(cx - halfW, cy - halfH, cx + halfW, cy + halfH);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(7).add(box).add(radius).add(opacity).add(rotationDeg).bytes(source.rgba.data(), source.rgba.size()).value});
        }
        return;
    }
    for (int y = area.y; y < area.bottom(); ++y) {
        for (int x = area.x; x < area.right(); ++x) {
            // Pixel ramené dans le repère de la boîte non tournée
            const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
            const float px = cx + dx * cos + dy * sin, py = cy - dx * sin + dy * cos;
            const float coverage = coverageOf(roundedDistance(box, radius, px, py));
            if (coverage <= 0) {
                continue;
            }
            const float u = std::clamp((px - box.x) / box.w * source.width - 0.5f, 0.0f, source.width - 1.0f);
            const float v = std::clamp((py - box.y) / box.h * source.height - 0.5f, 0.0f, source.height - 1.0f);
            const int u0 = static_cast<int>(u), v0 = static_cast<int>(v);
            const int u1 = std::min(u0 + 1, source.width - 1), v1 = std::min(v0 + 1, source.height - 1);
            auto pixel = [&source](int i, int j) {
                const uint8_t* p = source.at(i, j);
                return Color{p[0], p[1], p[2], p[3]};
            };
            const Color color = mixColors(mixColors(pixel(u0, v0), pixel(u1, v0), u - u0),
                                          mixColors(pixel(u0, v1), pixel(u1, v1), u - u0), v - v0);
            blend(x, y, color, coverage * opacity);
        }
    }
    dirty_ = dirty_.unite(area);
}

void Canvas::mask(const uint8_t* coverage, int w, int h, int x, int y, Color color) {
    const IRect area = IRect{x, y, w, h}.intersect(clip_);
    if (record_) {
        if (!area.empty()) {
            record_->push_back({area, Hash{}.add(8).add(x).add(y).add(w).add(color).bytes(coverage, static_cast<size_t>(w) * h).value});
        }
        return;
    }
    for (int row = area.y; row < area.bottom(); ++row) {
        for (int column = area.x; column < area.right(); ++column) {
            blend(column, row, color, coverage[(row - y) * w + (column - x)] / 255.0f);
        }
    }
    dirty_ = dirty_.unite(area);
}

IRect Canvas::takeDirty() {
    const IRect dirty = dirty_;
    dirty_ = {};
    return dirty;
}

} // namespace cdpstyle
