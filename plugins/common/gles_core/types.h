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
// Format portrait : téléphone tenu droit, tuner et lecteur USB seulement (cahier Android,
// EF-AND-30)
constexpr SceneFormat kPortraitFormat{460.0f, 1000.0f};
// Téléphone tenu en travers (Android) : afficheur à gauche, grosses touches à droite
constexpr SceneFormat kWideFormat{844.0f, 390.0f};

// Mise en page d'un appareil : les trois formats ci-dessus
enum class LayoutShape { Standard, Compact, Portrait, Wide };

// Le format compact (très allongé) a son propre relief (boîtier plat, sans reflet de façade) ; le
// standard, le portrait et leurs extensions partagent celui de la façade d'origine. Un appareil
// compact agrandi en hauteur (pile sur tablette) reste plus de 2,5 fois plus large que haut
constexpr bool isCompactFormat(SceneFormat format) {
    return format.width >= 2.5f * format.height && format.height <= 330.0f;
}

// Mise en page demandée à un appareil (tuner, lecteur USB) : la forme de base et, pour un écran
// dynamique (Android, cahier EF-AND-28), le format cible de même proportion que l'écran ; la
// mise en page est alors étendue à ce format sans déformer ses touches ni ses afficheurs
// (layout_fit.h). `target` nul : format de base de la forme
struct LayoutRequest {
    LayoutShape shape{LayoutShape::Standard};
    SceneFormat target{0.0f, 0.0f};
    bool leftHanded{false};   // forme compacte : blocs échangés
    bool disc{true};          // faux : pas de lecteur de CD (Android), les touches CD et Bluetooth sont retirées
};

// Plafonds Full HD (EF-GEO-11) : largeur d'une scène, hauteur cumulée de la pile
constexpr float kMaxSceneWidth = 1920.0f;
constexpr float kMaxStackHeight = 1080.0f;
static_assert(kStandardFormat.width <= kMaxSceneWidth && kCompactFormat.width <= kMaxSceneWidth &&
                  kPortraitFormat.height <= kMaxStackHeight,
              "largeur de scène au-delà du plafond Full HD");

// Pile d'appareils compacts (EF-PILE-01) : trois appareils ; marges, pieds et hauteur de la pile
// viennent de commun/pile.json (ui_settings.h)
constexpr int kPileCount = 3;

// Alias du format standard, conservés pour le code qui n'est pas encore paramétré
constexpr float kSceneWidth = kStandardFormat.width;
constexpr float kSceneHeight = kStandardFormat.height;

} // namespace cdp3d
