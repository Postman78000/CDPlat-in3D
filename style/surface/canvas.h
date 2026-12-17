#pragma once

// Toile des styles : formes lissées, dégradés, ombres et images, avec relevé de la zone modifiée
// pour ne présenter à l'écran que ce qui a changé. Les coordonnées sont en pixels

#include "image.h"

#include <utility>
#include <vector>

namespace cdpstyle {

struct Box {
    float x{0}, y{0}, w{0}, h{0};
};

struct Point {
    float x{0}, y{0};
};

struct Stop {
    float at{0};        // 0 à 1
    Color color;
};

// Remplissage : couleur unie, dégradé linéaire ou radial, comme en CSS
struct Paint {
    enum class Kind { Solid, Linear, Radial };
    Kind kind{Kind::Solid};
    Color color;
    float angle{180};                   // linéaire, degrés CSS : 180 = de haut en bas
    float centerX{0.5f}, centerY{0.5f}; // radial, en fraction de la boîte
    std::vector<Stop> stops;

    static Paint solid(Color c) {
        Paint p;
        p.color = c;
        return p;
    }
    static Paint linear(float angle, std::vector<Stop> stops) {
        Paint p;
        p.kind = Kind::Linear;
        p.angle = angle;
        p.stops = std::move(stops);
        return p;
    }
    static Paint radial(float centerX, float centerY, std::vector<Stop> stops) {
        Paint p;
        p.kind = Kind::Radial;
        p.centerX = centerX;
        p.centerY = centerY;
        p.stops = std::move(stops);
        return p;
    }
    // Couleur au point (px, py) de la boîte
    Color at(const Box& box, float px, float py) const;
};

struct Shadow {
    float x{0}, y{0};
    float blur{0};
    float spread{0};
    Color color;
    bool inset{false};
};

// Un tracé noté sans être dessiné : sa zone et l'empreinte de ses paramètres
struct DrawOp {
    IRect area;
    uint64_t hash{0};
};

// Pixel d'origine, pour effacer un tracé animé sans redessiner ce qu'il recouvrait
struct SavedPixel {
    int x{0}, y{0};
    uint8_t rgba[4]{};
};

class Canvas {
public:
    void resize(int width, int height);
    int width() const { return image_.width; }
    int height() const { return image_.height; }
    const Image& image() const { return image_; }
    IRect bounds() const { return image_.bounds(); }

    // Limite de dessin (redessin partiel) ; sans argument : toute la toile
    void setClip(const IRect& clip) { clip_ = clip.intersect(bounds()); }
    void resetClip() { clip_ = bounds(); }
    // Tant que `ops` n'est pas nul, les tracés y sont notés au lieu d'être dessinés
    void record(std::vector<DrawOp>* ops) { record_ = ops; }

    void clear(Color color);
    void fill(const Box& box, const Paint& paint, float radius = 0);
    void stroke(const Box& box, const Paint& paint, float width, float radius = 0);
    void shadow(const Box& box, const Shadow& shadow, float radius = 0);
    // Segment à bouts ronds (aiguille, rayon)
    void line(Point from, Point to, float width, Color color);
    // Arc de cercle à bouts ronds ; degrés, 0 à droite, sens horaire
    void arc(Point center, float radius, float startDeg, float endDeg, float width, Color color);
    void polygon(const std::vector<Point>& points, const Paint& paint);
    // Cercle fin, hors du dessin noté : seul l'anneau est parcouru, les pixels recouverts sont gardés
    void ring(Point center, float radius, float width, Color color, std::vector<SavedPixel>* under = nullptr);
    void restore(std::vector<SavedPixel>& under);     // les rend dans l'ordre inverse, puis vide la liste
    // Image mise à la taille de la boîte, coins arrondis, tournée autour de son centre
    void draw(const Image& source, const Box& box, float radius = 0, float opacity = 1.0f,
              float rotationDeg = 0);
    // Couverture 8 bits (glyphe) teintée
    void mask(const uint8_t* coverage, int w, int h, int x, int y, Color color);

    // Zone modifiée depuis le dernier appel, rendue puis remise à zéro
    IRect takeDirty();

private:
    // Pixels de la limite de dessin touchés par la boîte
    IRect region(float x0, float y0, float x1, float y1) const;
    void blend(int x, int y, Color color, float coverage);

    Image image_;
    IRect clip_;
    std::vector<DrawOp>* record_{nullptr};
    IRect dirty_;
};

} // namespace cdpstyle
