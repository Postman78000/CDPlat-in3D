#pragma once

// Le carrousel en OpenGL ES 2.0. Sur la sortie framebuffer du Raspberry, SDL prend l'écran (KMS) le
// temps de la fenêtre des albums, puis le rend. Sur un bureau, une fenêtre sans bord recouvre celle
// de l'application. Rien n'est gardé une fois fermé

#include "style/moteur/carrousel.h"
#include "style/moteur/node.h"

#include <memory>
#include <string>

struct SDL_Window;

namespace cdpstyle {

class CarouselGles {
public:
    CarouselGles();
    ~CarouselGles();
    CarouselGles(const CarouselGles&) = delete;
    CarouselGles& operator=(const CarouselGles&) = delete;

    // `rotation` : celle de l'écran, 0, 90, 180 ou 270 degrés. `over` : la fenêtre du bureau à
    // recouvrir, nulle sur la sortie directe
    bool open(const Style& style, int rotation, std::string& error, SDL_Window* over = nullptr);
    void close();
    bool isOpen() const;
    // Dessine si quelque chose a changé ; vrai tant que l'animation demande une autre image
    bool draw(const Window& window, const std::string& closeText);
    // Sortie directe seulement. Faux : le système demande l'arrêt du programme
    bool pumpEvents();
    const CarouselLayout& layout() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cdpstyle
