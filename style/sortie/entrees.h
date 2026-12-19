#pragma once

// Entrées Linux (evdev) de la sortie directe : toucher, souris, clavier et télécommande traduits
// en contacts à l'écran et en noms de touches (« Enter », « ArrowUp », « a »...). Aucun accès au
// matériel ici : les événements sont fournis par l'appelant

#ifdef __linux__

#include <string>
#include <vector>

namespace cdpstyle {

struct Input {
    enum class Type { Down, Move, Up, Wheel, Key } type{Type::Key};
    float x{0}, y{0};       // pixels de l'écran
    int step{0};            // molette : +1 vers le haut
    std::string key{};
    bool ctrl{false}, shift{false}, repeat{false};
};

struct Pointer {            // pointeur de souris, commun à tous les périphériques
    float x{0}, y{0};
    bool moved{false};
};

struct InputDevice {
    int fd{-1};
    std::string node;           // « event3 » : reconnaître un périphérique déjà ouvert
    bool touch{false};
    bool mouse{false};
    int minX{0}, maxX{1}, minY{0}, maxY{1};
    // État en cours de lecture
    int x{0}, y{0}, slot{0};
    bool down{false}, wasDown{false}, moved{false};
};

class InputDecoder {
public:
    InputDecoder(int width, int height, bool azerty);
    void event(InputDevice& device, int type, int code, int value, std::vector<Input>& out);
    // Écran monté tourné (0, 90, 180 ou 270) : les contacts sont donnés dans l'image tournée, et
    // la souris se déplace comme l'utilisateur la voit
    void rotate(int degrees);
    const Pointer& pointer() const { return pointer_; }
    Pointer& pointer() { return pointer_; }

private:
    std::string keyName(int code) const;

    int width_, height_;        // dimensions de l'image, telle qu'elle est vue
    int panelWidth_, panelHeight_;
    int rotation_{0};
    bool azerty_;
    bool ctrl_{false}, shift_{false};
    Pointer pointer_;
};

} // namespace cdpstyle

#endif
