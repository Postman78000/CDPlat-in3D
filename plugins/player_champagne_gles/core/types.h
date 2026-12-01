#pragma once

#include <array>

namespace cdp3d {

// Point en coordonnées de ressources.json : origine en haut à gauche, y vers le bas
struct Point {
    float x{0};
    float y{0};
};

struct Rect {
    float x{0}, y{0}, w{0}, h{0};

    bool contains(Point p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
    Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
};

struct Rgb {
    float r{0}, g{0}, b{0};   // 0..1

    static Rgb bytes(int r, int g, int b) { return {r / 255.0f, g / 255.0f, b / 255.0f}; }
};

// Finition de la façade (voir finish.h)
enum class Finish { Champagne, Silver, Black };

constexpr float kSceneWidth = 1024.0f;
constexpr float kSceneHeight = 600.0f;

} // namespace cdp3d
