#pragma once

// Sortie directe sur le framebuffer Linux (/dev/fb0), sans serveur graphique ni OpenGL : celle du
// Raspberry Pi. Reçoit la toile à la taille de l'écran et rend les entrées

#ifdef __linux__

#include "entrees.h"
#include "style/surface/canvas.h"

#include <chrono>
#include <memory>
#include <set>
#include <string>

namespace cdpstyle {

class Framebuffer {
public:
    Framebuffer() = default;
    ~Framebuffer();                             // rend la console au texte
    Framebuffer(const Framebuffer&) = delete;
    Framebuffer& operator=(const Framebuffer&) = delete;

    // `device` vide : /dev/fb0. `azerty` : disposition du clavier
    bool open(const std::string& device, bool azerty, std::string& error);
    // Mise en page portrait sur un écran en paysage : une bande debout au centre, le reste noir
    void portrait();
    // Écran monté tourné : l'image est tournée de 0, 90, 180 ou 270 degrés (sens horaire).
    // La toile est ensuite à redonner en entier, à la taille de width() sur height()
    void rotate(int degrees);
    int rotation() const { return rotation_; }
    int width() const { return width_; }
    int height() const { return height_; }
    // La toile doit rester valable : le pointeur de la souris y reprend ce qu'il recouvre
    void present(const Canvas& canvas, const std::vector<IRect>& areas);
    // Rallume l'écran : le noyau l'éteint après un moment sans frappe à la console
    void unblank();
    // Entrées en attente ; attend au plus `timeoutMs` s'il n'y en a pas
    void poll(std::vector<Input>& events, int timeoutMs);

private:
    void copy(const Canvas& canvas, const IRect& area);
    void put(int x, int y, uint8_t r, uint8_t g, uint8_t b);
    void drawPointer();
    void openInputs();

    int fd_{-1};
    int tty_{-1};
    uint8_t* map_{nullptr};
    size_t length_{0};
    int rotation_{0};
    int screenWidth_{0}, screenHeight_{0};
    int originX_{0};            // bord gauche de la bande, en mode portrait
    int width_{0}, height_{0}, bytes_{0}, stride_{0}, offsetX_{0}, offsetY_{0};
    struct Channel { int shift{0}, size{8}; } red_, green_, blue_;
    std::vector<InputDevice> devices_;
    // Périphériques apparus après le lancement (écran lent à s'annoncer, branchement à chaud)
    std::set<std::string> knownInputs_;
    std::chrono::steady_clock::time_point nextScan_{};
    bool hotplug_{false};
    std::unique_ptr<InputDecoder> decoder_;
    const Canvas* canvas_{nullptr};
    // La flèche : montrée par un mouvement de souris, cachée par un toucher. La déclaration d'un
    // périphérique ne suffit pas : la prise HDMI du Raspberry se donne pour une souris
    bool mouse_{false};
    // Effacement remis au premier dessin : l'écran d'attente du démarrage reste jusque-là
    bool clear_{false};
    IRect pointer_{};           // place occupée par la flèche à l'écran
};

} // namespace cdpstyle

#endif
