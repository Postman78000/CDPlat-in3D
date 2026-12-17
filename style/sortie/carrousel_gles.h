#pragma once

// Le carrousel en OpenGL ES 2.0, par-dessus la sortie framebuffer du Raspberry : SDL prend l'écran
// (KMS) le temps de la fenêtre des albums, puis le rend. Rien n'est gardé une fois fermé

#include "style/moteur/carrousel.h"
#include "style/moteur/node.h"

#include <memory>
#include <string>

namespace cdpstyle {

class CarouselGles {
public:
    CarouselGles();
    ~CarouselGles();
    CarouselGles(const CarouselGles&) = delete;
    CarouselGles& operator=(const CarouselGles&) = delete;

    // `rotation` : celle de l'écran, 0, 90, 180 ou 270 degrés
    bool open(const Style& style, int rotation, std::string& error);
    void close();
    bool isOpen() const;
    // Dessine si quelque chose a changé ; vrai tant que l'animation demande une autre image
    bool draw(const Window& window, const std::string& closeText);
    // Faux : le système demande l'arrêt du programme
    bool pumpEvents();
    const CarouselLayout& layout() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cdpstyle
