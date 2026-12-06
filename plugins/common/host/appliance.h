#pragma once

// Contrat commun des appareils de la mini-chaîne (§8.1). L'hôte ne connaît que
// lui : aucune règle propre au lecteur de CD ou au tuner

#include <string>

namespace cdphost {

class IAppliance {
public:
    virtual ~IAppliance() = default;
    // « cd » ou « radio »
    virtual std::string id() const = 0;
    virtual bool isOn() const = 0;
    // Mise en marche à l'arrivée par bascule
    virtual void activate() = 0;
    // Mise sous tension demandée par un bouton de choix d'appareil (mode 4/3, appareil affiché
    // éteint) : l'appareil s'allume sans démarrer la lecture (cahier §E1)
    virtual void activateIdle() { activate(); }
    // Arrêt, enregistrement de l'état, mise en veille et libération de la sortie
    // audio : l'autre appareil peut l'ouvrir ensuite
    virtual void deactivate() = 0;
    // true : mis en marche avant l'animation de bascule, qui fait partie de sa
    // mise sous tension ; sinon à la fin de l'animation
    virtual bool startsBeforeAnimation() const { return false; }
};

} // namespace cdphost
