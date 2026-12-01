#include "radio_gauge.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace radio3d {

using cdp3d::Rgba;
using cdp3d::Surface;
using cdp3d::TrueTypeFont;

namespace {

constexpr float kPi = 3.14159265358979f;

constexpr std::array<double, 7> kVuMarks = {-20, -10, -5, -2, 0, 1, 3};
const char* const kVuLabels[] = {"-20", "-10", "-5", "-2", "0", "+1", "+3"};

void centred(Surface& surface, TrueTypeFont& font, const std::string& text, float cx, float cy,
             float size, Rgba color, float spacing = 0) {
    font.draw(surface, text, cx - font.textWidth(text, size, spacing) / 2, cy, size, color,
              spacing);
}

// Corps réduit pour que le texte tienne dans `width`
float fitted(TrueTypeFont& font, const std::string& text, float width, float size,
             float spacing) {
    const float natural = font.textWidth(text, size, spacing);
    return natural > width ? std::max(8.0f, size * width / natural) : size;
}

Rgba bytes(Rgb c, uint8_t alpha = 255) {
    const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };
    return {byte(c.r), byte(c.g), byte(c.b), alpha};
}

std::string upperAscii(std::string text) {
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size()) {
            const unsigned char next = static_cast<unsigned char>(text[i + 1]);
            if (next >= 0xA0 && next <= 0xBE && next != 0xB7) {
                text[i + 1] = static_cast<char>(next - 0x20);
            }
            ++i;
        } else if (c >= 'a' && c <= 'z') {
            text[i] = static_cast<char>(c - 32);
        }
    }
    return text;
}

// Coupe un texte UTF-8 trop large et ajoute « … »
std::string clipped(TrueTypeFont& font, std::string text, float width, float size,
                    float spacing) {
    if (font.textWidth(text, size, spacing) <= width) {
        return text;
    }
    while (!text.empty() && font.textWidth(text + "\xE2\x80\xA6", size, spacing) > width) {
        while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) {
            text.pop_back();
        }
        if (!text.empty()) {
            text.pop_back();
        }
    }
    return text + "\xE2\x80\xA6";
}

} // namespace

float vuFraction(double db) {
    if (db <= kVuMarks.front()) {
        return 0;
    }
    for (size_t i = 1; i < kVuMarks.size(); ++i) {
        if (db <= kVuMarks[i]) {
            const double part = (db - kVuMarks[i - 1]) / (kVuMarks[i] - kVuMarks[i - 1]);
            return static_cast<float>((static_cast<double>(i - 1) + part) /
                                      (kVuMarks.size() - 1));
        }
    }
    return 1;
}

VuGeometry vuGeometry(float width, float height) {
    return {width / 2, height * 1.04f, height * 0.74f, height * 0.84f};
}

void drawVuFace(Surface& surface, TrueTypeFont& font, bool lit) {
    const float w = surface.logicalWidth();
    const float h = surface.logicalHeight();
    const VuGeometry geometry = vuGeometry(w, h);
    // Fond crème éclairé par le bas ; gris foncé en veille
    for (int band = 0; band < 24; ++band) {
        const float t = static_cast<float>(band) / 23;
        const auto mix = [t](int top, int bottom) {
            return static_cast<uint8_t>(top + (bottom - top) * t);
        };
        const Rgba color = lit ? Rgba{mix(222, 250), mix(201, 234), mix(158, 196), 255}
                               : Rgba{mix(66, 84), mix(63, 80), mix(56, 71), 255};
        surface.fillRect(0, h * band / 24, w, h / 24 + 1, color);
    }
    const Rgba ink = lit ? Rgba{34, 28, 20, 255} : Rgba{26, 25, 22, 255};
    const Rgba red = lit ? Rgba{192, 48, 32, 255} : Rgba{92, 34, 26, 255};
    const float zeroAngle = vuAngle(0);
    surface.arc(geometry.pivotX, geometry.pivotY, geometry.arcRadius, 2.2f,
                -kVuSweepDeg / 2, zeroAngle, ink);
    surface.arc(geometry.pivotX, geometry.pivotY, geometry.arcRadius + 1.5f, 6.0f, zeroAngle,
                kVuSweepDeg / 2, red);
    for (size_t i = 0; i < kVuMarks.size(); ++i) {
        const float angle = vuAngle(kVuMarks[i]) * kPi / 180;
        const float s = std::sin(angle), c = std::cos(angle);
        const auto at = [&](float radius) {
            return std::pair<float, float>(geometry.pivotX + radius * s,
                                           geometry.pivotY - radius * c);
        };
        const auto inner = at(geometry.arcRadius - 12);
        const auto outer = at(geometry.arcRadius + 1);
        surface.line(inner.first, inner.second, outer.first, outer.second, 2.0f, ink);
        const auto label = at(geometry.arcRadius + 15);
        centred(surface, font, kVuLabels[i], label.first, label.second, 11,
                kVuMarks[i] > 0 ? red : ink);
    }
    centred(surface, font, "VU", w / 2, h * 0.72f, 18, ink, 2);
}

void drawDialBand(Surface& surface, TrueTypeFont& font, const DialLayout& dial, int stations,
                  const std::vector<webradio::Zone>& zones, const std::string& current,
                  bool lit) {
    surface.clear();
    const float w = surface.logicalWidth();
    const Rgba ink = lit ? Rgba{206, 188, 146, 255} : Rgba{80, 76, 66, 255};
    const Rgba bright = lit ? Rgba{255, 250, 232, 255} : ink;
    if (stations < 1) {
        return;
    }
    // Marges d'un demi-numéro aux extrémités
    constexpr float kEdge = 8;
    const auto x = [&](float index) {
        return kEdge + (w - 2 * kEdge) * (stations > 1 ? index / (stations - 1) : 0.5f);
    };
    const float base = dial.tickBottom;
    surface.line(x(0), dial.tickTop, x(static_cast<float>(stations - 1)), dial.tickTop, 1.0f,
                 ink);
    for (int i = 0; i < stations; ++i) {
        const bool major = i % 8 == 7 || i == 0 || i == stations - 1;
        surface.line(x(static_cast<float>(i)), dial.tickTop, x(static_cast<float>(i)),
                     major ? base : dial.tickTop + (base - dial.tickTop) * 0.45f,
                     major ? 1.4f : 0.9f, ink);
    }
    std::vector<int> numbers{1, stations / 4, stations / 2, 3 * stations / 4, stations};
    int previous = 0;
    for (const int value : numbers) {
        if (value <= previous) {
            continue;
        }
        previous = value;
        centred(surface, font, std::to_string(value), x(static_cast<float>(value - 1)),
                dial.numbers, 10, ink);
    }
    float freeFrom = 0;
    for (const webradio::Zone& zone : zones) {
        const float left = x(static_cast<float>(zone.first));
        const float right = x(static_cast<float>(zone.first + zone.count - 1));
        const float room = std::max(34.0f, right - left + (w - 2 * kEdge) / stations);
        const float size = fitted(font, zone.genre, room, 12, 2);
        const std::string name = clipped(font, zone.genre, room, size, 2);
        const float width = font.textWidth(name, size, 2);
        // Les noms de zones étroites ne se recouvrent pas
        const float start = std::clamp((left + right - width) / 2, freeFrom,
                                       std::max(freeFrom, w - width));
        if (start + width <= w) {
            font.draw(surface, name, start, dial.genres, size,
                      zone.genre == current ? bright : ink, 2);
            freeFrom = start + width + 6;
        }
    }
}

void drawGeneratedLogo(Surface& surface, TrueTypeFont& font, Rgb accent,
                       const std::string& name, const std::string& tags) {
    surface.clear();
    const float w = surface.logicalWidth();
    const float h = surface.logicalHeight();
    const float cx = w / 2;
    const float cy = h * 0.43f;
    const float radius = std::min(w, h) * 0.22f;
    const Rgba tint = bytes(accent);
    surface.arc(cx, cy, radius, 2.2f, 0, 360, tint);
    // Pictogramme d'ondes posé sur un trait
    const float base = cy + radius * 0.26f;
    surface.fillRect(cx - radius * 0.09f, base - radius * 0.09f, radius * 0.18f,
                     radius * 0.18f, tint, radius * 0.09f);
    surface.arc(cx, base, radius * 0.30f, 3.4f, -62, 62, tint);
    surface.arc(cx, base, radius * 0.52f, 3.4f, -62, 62, tint);
    surface.line(cx - radius * 0.65f, base + radius * 0.2f, cx + radius * 0.65f,
                 base + radius * 0.2f, 1.4f, tint);
    const std::string title = upperAscii(name);
    const float room = w * 0.86f;
    const float size = std::max(13.0f, fitted(font, title, room, 21, 3.5f));
    centred(surface, font, clipped(font, title, room, size, 3.5f), cx, cy + radius + 34, size,
            {243, 232, 210, 255}, 3.5f);
    const float small = fitted(font, tags, room, 12, 1.5f);
    centred(surface, font, clipped(font, tags, room, small, 1.5f), cx, cy + radius + 56, small,
            tint, 1.5f);
}

void drawWifi(Surface& surface, float cx, float bottom, float size, int bars, Rgba lit,
              Rgba dark) {
    const float dot = size * 0.14f;
    surface.fillRect(cx - dot, bottom - 2 * dot, 2 * dot, 2 * dot, bars >= 1 ? lit : dark, dot);
    for (int arc = 1; arc <= 3; ++arc) {
        surface.arc(cx, bottom - dot, size * (0.18f + 0.26f * arc), size * 0.13f, -46, 46,
                    bars >= arc + 1 ? lit : dark);
    }
}

} // namespace radio3d
