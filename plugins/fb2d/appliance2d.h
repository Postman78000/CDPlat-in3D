#pragma once

// Ce que l'hôte 2D demande à un appareil (lecteur de CD, tuner...) : des contacts en pixels de
// l'image, un avancement de la logique, et le dessin de ce qui a changé (issue #34).

#include "canvas.h"

#include "plugins/common/host/appliance.h"

#include <functional>
#include <string>

namespace fb2d {

class Appliance2d : public cdphost::IAppliance {
public:
    // Taille de l'image de l'appareil, en pixels
    virtual int width() const = 0;
    virtual int height() const = 0;

    // Branche la logique d'écran sur le moteur ; `requestSwitch` : bascule vers un autre appareil
    virtual void connect(std::function<void(const std::string&)> requestSwitch) = 0;
    // Arrête les services (pochettes, réseau) avant la destruction
    virtual void disconnect() {}

    // Contacts, en pixels de l'image
    virtual void pointerDown(float x, float y) = 0;
    virtual void pointerMove(float x, float y) = 0;
    virtual void pointerUp(float x, float y) = 0;
    virtual void pointerCancel() = 0;
    virtual void wheel(float x, float y, int direction) = 0;
    virtual void key(const std::string& name, bool ctrl) = 0;

    // À appeler à chaque tour de boucle : avance la logique ; true si le modèle a changé
    virtual bool update(double nowMs) = 0;
    // Redessine ce qui a changé dans `canvas` ; rend la zone modifiée
    virtual IRect render(Canvas& canvas, double nowMs) = 0;
    // Une image doit être calculée sans événement (texte qui défile, voyant qui clignote)
    virtual bool needsFrame() const = 0;
    virtual bool quitRequested() const = 0;
    // Thread de mise à jour : relève le spectre ; true si de nouveaux niveaux sont prêts
    virtual bool background() { return false; }
    // Le prochain render() redessine tout (l'appareil vient d'être affiché)
    virtual void invalidate() {}
};

} // namespace fb2d
