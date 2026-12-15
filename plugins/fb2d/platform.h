#pragma once

// Sortie et entrées de l'interface 2D (issue #34) : une fenêtre SDL pour les essais sur un poste de
// travail, le framebuffer Linux (/dev/fb0) avec souris et écran tactile (evdev) sur le Raspberry Pi.

#include "canvas.h"

#include <memory>
#include <string>
#include <vector>

namespace fb2d {

struct InputEvent {
    enum class Type { PointerDown, PointerMove, PointerUp, Wheel, Key, Quit } type{Type::Quit};
    float x{0}, y{0};      // pixels de l'écran
    int direction{0};      // molette : > 0 vers le bas de la liste
    std::string key;       // nom au format KeyboardEvent.key
    bool ctrl{false};
};

class IPlatform {
public:
    virtual ~IPlatform() = default;
    // Ouvre la sortie ; false : `error`
    virtual bool open(std::string& error) = 0;
    // Taille réelle de l'écran, en pixels (valable après open)
    virtual int width() const = 0;
    virtual int height() const = 0;
    // Présente la zone `area` de la toile
    virtual void present(const Canvas& canvas, const IRect& area) = 0;
    // Entrées en attente ; attend au plus `timeoutMs` s'il n'y en a pas
    virtual void poll(std::vector<InputEvent>& events, int timeoutMs) = 0;
    // Réveille poll() depuis un autre thread
    virtual void wake() = 0;
};

// Fenêtre SDL de `width` x `height` (essais sous Windows et Linux)
std::unique_ptr<IPlatform> makeWindowPlatform(int width, int height, const std::string& title);
// Framebuffer Linux ; nul hors de Linux. `device` : « /dev/fb0 » par défaut si vide
std::unique_ptr<IPlatform> makeFramebufferPlatform(const std::string& device);

} // namespace fb2d
