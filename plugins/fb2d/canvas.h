#pragma once

// Toile de l'interface 2D : une image que l'on recompose par morceaux et dont on relève la zone
// modifiée, pour ne présenter au framebuffer que ce qui a changé (issue #34, point 8).

#include "image.h"

namespace cdp3d {
class Surface;
}

namespace fb2d {

class Canvas {
public:
    void resize(int width, int height) {
        image_.resize(width, height);
        dirty_ = {};
    }
    int width() const { return image_.width; }
    int height() const { return image_.height; }
    const Image& image() const { return image_; }
    IRect bounds() const { return image_.bounds(); }

    // Recopie, sans mélange, la partie de `source` posée en (x, y) qui tombe dans `clip`
    void copy(const Image& source, int x, int y, const IRect& clip);
    // Pose `source` en (x, y), mélangée selon son alpha, limitée à `clip`
    void blend(const Image& source, int x, int y, const IRect& clip);
    // Pose un texte ou un dessin de Surface en (x, y), mélangé, limité à `clip`
    void blend(const cdp3d::Surface& surface, int x, int y, const IRect& clip);
    // Remplit `area` d'une couleur opaque
    void fill(const IRect& area, uint8_t r, uint8_t g, uint8_t b);

    // Zone modifiée depuis le dernier appel, rendue puis remise à zéro
    IRect takeDirty() {
        const IRect d = dirty_;
        dirty_ = {};
        return d;
    }

private:
    void touch(const IRect& area) { dirty_ = dirty_.unite(area); }

    Image image_;
    IRect dirty_;
};

} // namespace fb2d
