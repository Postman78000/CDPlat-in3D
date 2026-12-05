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
enum class Finish { Champagne, Silver, Black, Mahogany };

// Taille d'une scène en unités de mise en page (une unité = un pixel à l'échelle 1)
struct SceneFormat {
    float width{1024.0f};
    float height{600.0f};
};

// Format standard : celui de tous les appareils jusqu'à la version 3.2.x
constexpr SceneFormat kStandardFormat{1024.0f, 600.0f};
// Format compact : 2 fois moins haut, presque 2 fois plus large (cahier « Format compact et
// mode pile »)
constexpr SceneFormat kCompactFormat{1920.0f, 300.0f};

// Plafonds Full HD (EF-GEO-11) : largeur d'une scène, hauteur cumulée de la pile
constexpr float kMaxSceneWidth = 1920.0f;
constexpr float kMaxStackHeight = 1080.0f;
static_assert(kStandardFormat.width <= kMaxSceneWidth && kCompactFormat.width <= kMaxSceneWidth,
              "largeur de scène au-delà du plafond Full HD");

// Pile d'appareils compacts (EF-PILE-01) : trois appareils ; marges, pieds et hauteur de la pile
// viennent de commun/pile.json (ui_settings.h)
constexpr int kPileCount = 3;

// Alias du format standard, conservés pour le code qui n'est pas encore paramétré
constexpr float kSceneWidth = kStandardFormat.width;
constexpr float kSceneHeight = kStandardFormat.height;

} // namespace cdp3d
