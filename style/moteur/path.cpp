#include "path.h"

#include <cctype>
#include <cmath>
#include <cstdlib>

namespace cdpstyle {
namespace {

constexpr float kPi = 3.14159265358979f;

// Arc SVG (rotation d'ellipse ignorée : les icônes n'en ont pas)
void arcTo(std::vector<Point>& line, Point from, float rx, float ry, bool large, bool sweep, Point to) {
    rx = std::fabs(rx);
    ry = std::fabs(ry);
    const float hx = (from.x - to.x) / 2, hy = (from.y - to.y) / 2;
    if (rx <= 0 || ry <= 0 || (hx == 0 && hy == 0)) {
        line.push_back(to);
        return;
    }
    const float over = hx * hx / (rx * rx) + hy * hy / (ry * ry);
    if (over > 1) {
        rx *= std::sqrt(over);
        ry *= std::sqrt(over);
    }
    const float top = rx * rx * ry * ry - rx * rx * hy * hy - ry * ry * hx * hx;
    const float bottom = rx * rx * hy * hy + ry * ry * hx * hx;
    const float factor = (large == sweep ? -1.0f : 1.0f) * std::sqrt(std::max(0.0f, top / bottom));
    const float cx = factor * rx * hy / ry + (from.x + to.x) / 2;
    const float cy = -factor * ry * hx / rx + (from.y + to.y) / 2;
    const float start = std::atan2((from.y - cy) / ry, (from.x - cx) / rx);
    float span = std::atan2((to.y - cy) / ry, (to.x - cx) / rx) - start;
    if (sweep && span < 0) {
        span += 2 * kPi;
    } else if (!sweep && span > 0) {
        span -= 2 * kPi;
    }
    const int steps = std::max(2, static_cast<int>(std::ceil(std::fabs(span) / (kPi / 32))));
    for (int i = 1; i <= steps; ++i) {
        const float a = start + span * i / steps;
        line.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
}

} // namespace

std::vector<std::vector<Point>> flattenPath(const std::string& path) {
    std::vector<std::vector<Point>> lines;
    const char* p = path.c_str();
    char command = 0;
    Point at{}, start{};
    auto skip = [&p] {
        while (*p == ' ' || *p == ',') {
            ++p;
        }
    };
    auto number = [&](float& out) {
        skip();
        char* end = nullptr;
        out = std::strtof(p, &end);
        const bool read = end != p;
        p = end;
        return read;
    };
    while (skip(), *p) {
        if (std::isalpha(static_cast<unsigned char>(*p))) {
            command = *p++;
        }
        const bool relative = std::islower(static_cast<unsigned char>(command)) != 0;
        const Point base = relative ? at : Point{};
        float a = 0, b = 0;
        switch (std::toupper(static_cast<unsigned char>(command))) {
            case 'Z':
                if (!lines.empty()) {
                    lines.back().push_back(start);
                }
                at = start;
                command = 0;
                continue;
            case 'M':
                if (!number(a) || !number(b)) {
                    return lines;
                }
                at = start = {base.x + a, base.y + b};
                lines.push_back({at});
                command = relative ? 'l' : 'L';     // les couples suivants sont des segments
                continue;
            case 'L':
                if (!number(a) || !number(b)) {
                    return lines;
                }
                at = {base.x + a, base.y + b};
                break;
            case 'H':
                if (!number(a)) {
                    return lines;
                }
                at.x = base.x + a;
                break;
            case 'V':
                if (!number(a)) {
                    return lines;
                }
                at.y = base.y + a;
                break;
            case 'A': {
                float rotation = 0, large = 0, sweep = 0, x = 0, y = 0;
                if (!number(a) || !number(b) || !number(rotation) || !number(large) || !number(sweep) ||
                    !number(x) || !number(y) || lines.empty()) {
                    return lines;
                }
                const Point to{base.x + x, base.y + y};
                arcTo(lines.back(), at, a, b, large != 0, sweep != 0, to);
                at = to;
                continue;
            }
            default:
                return lines;
        }
        if (lines.empty()) {
            return lines;
        }
        lines.back().push_back(at);
    }
    return lines;
}

} // namespace cdpstyle
