#pragma once

// Carrousel des pochettes en perspective : place des albums à l'écran et gestes. Sans OpenGL, pour
// être essayé partout ; le dessin est dans style/sortie/carrousel_gles

#include "style/contrat/contract.h"

#include <vector>

namespace cdpstyle {

struct CarouselLayout {
    float width{0}, height{0};          // écran, tel qu'il est lu
    float strip{0};                     // bandeau du bas : album, artiste, rang et « fermer »
    float unit{0};                      // côté de la pochette centrale
    float centerY{0};                   // son milieu, depuis le haut
    float closeWidth{0};                // « fermer » : à droite du bandeau

    static CarouselLayout forScreen(float width, float height);
    // Place du milieu d'une pochette à `offset` albums du centre, depuis le milieu de l'écran
    float x(float offset) const;
};

// Glisser fait défiler ; toucher l'album central le lance, un voisin l'amène au centre
class CarouselTouch {
public:
    void press(float x, float y);
    std::vector<Command> move(const CarouselLayout& layout, float x, float y);
    std::vector<Command> release(const CarouselLayout& layout, const Window& window, float x, float y);

private:
    bool down_{false}, dragged_{false};
    float startX_{0}, startY_{0}, lastX_{0};
};

} // namespace cdpstyle
