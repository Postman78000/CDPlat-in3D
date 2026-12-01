#pragma once

// Image RGBA en mémoire (alpha non prémultiplié) : textes des LCD et popups.
// Port C++ de lcd-matrix.js, plus le texte TrueType des popups PIN et IR.

#include "types.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cdp3d {

struct Rgba {
    uint8_t r{0}, g{0}, b{0}, a{255};
};

class Surface {
public:
    // Taille logique et facteur de résolution ; efface le contenu
    void reset(float logicalWidth, float logicalHeight, float scale);
    void clear();

    int width() const { return width_; }        // en pixels
    int height() const { return height_; }
    float logicalWidth() const { return logicalWidth_; }
    float logicalHeight() const { return logicalHeight_; }
    float scale() const { return scale_; }
    const std::vector<uint8_t>& pixels() const { return pixels_; }
    Rgba pixel(int x, int y) const;

    // Coordonnées logiques ; bords anticrénelés, coins arrondis si radius > 0
    void fillRect(float x, float y, float w, float h, Rgba color, float radius = 0);
    // Segment épais à bouts ronds, et arc de cercle (angles en degrés, 0 vers le
    // haut, sens horaire), anticrénelés
    void line(float x0, float y0, float x1, float y1, float width, Rgba color);
    void arc(float cx, float cy, float radius, float width, float fromDeg, float toDeg,
             Rgba color);
    // Mélange un pixel avec une couverture 0..1
    void blend(int x, int y, Rgba color, float coverage);

private:
    int width_{0};
    int height_{0};
    float logicalWidth_{0};
    float logicalHeight_{0};
    float scale_{1};
    std::vector<uint8_t> pixels_;
};

namespace lcd {

struct Config {
    int dotSize{2};
    int dotGap{1};
    int charGap{2};
    Rgba color{60, 120, 255, 255};
    int scrollSpeedPx{2};
    bool drawSeparators{false};
    float dotRounding{0.3f};   // arrondi des points, en fraction de leur taille
};

int scaledDotSize(const Config& cfg);
int scaledDotGap(const Config& cfg);
int glyphWidth(const Config& cfg);
int glyphHeight(const Config& cfg);
int textWidth(const std::string& text, const Config& cfg);
// Abscisse du premier caractère, comme renderScroll de lcd-matrix.js
int scrollX(const std::string& text, int width, long long tick, bool scrolling, const Config& cfg);

void drawText(Surface& surface, const std::string& text, int x, int y, const Config& cfg);
// Zone de texte à 80 %, décalage vertical de 8 px
void renderScroll(Surface& surface, const std::string& text, long long tick, bool scrolling,
                  const Config& cfg);
// Matrice de points à pas libre : texte ASCII, points allumés en `color`,
// points éteints en `off` (alpha nul : non dessinés). x, y : coin haut gauche ;
// caractères de 5x7 points espacés d'un point
float matrixWidth(const std::string& ascii, float pitch);
void drawMatrix(Surface& surface, const std::string& ascii, float x, float y, float pitch,
                Rgba color, Rgba off = {0, 0, 0, 0});
// Ligne de la liste Bluetooth, avec icône de liaison si connecté
void renderLine(Surface& surface, const std::string& text, bool connected, const Config& cfg);

} // namespace lcd

// Texte TrueType (stb_truetype)
class TrueTypeFont {
public:
    TrueTypeFont();
    ~TrueTypeFont();
    TrueTypeFont(const TrueTypeFont&) = delete;
    TrueTypeFont& operator=(const TrueTypeFont&) = delete;

    // Les données doivent rester valides pendant toute la vie de l'objet
    bool load(const unsigned char* data);
    float textWidth(const std::string& text, float size, float letterSpacing = 0) const;
    // x : bord gauche ; centerY : milieu vertical des majuscules (coordonnées logiques)
    void draw(Surface& surface, const std::string& text, float x, float centerY, float size,
              Rgba color, float letterSpacing = 0) const;

private:
    struct Impl;
    Impl* impl_;
};

} // namespace cdp3d
