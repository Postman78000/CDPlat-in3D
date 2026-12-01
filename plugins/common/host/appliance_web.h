#pragma once

// Appareil dans l'hôte 2D : sa page, les fonctions qu'elle appelle et les états
// qu'il lui envoie. update() vient du fil de mise à jour de l'hôte ; les
// fonctions liées sont appelées par le fil graphique

#include "appliance.h"
#include "plugins/common/web_core/web_bridge.h"

#include <chrono>
#include <string>

namespace cdphost {

class IApplianceWeb : public IAppliance {
public:
    // Fichier HTML de la page, relatif au dossier des ressources
    virtual std::string page() const = 0;
    // Lie les fonctions propres à la page ; les noms ne se recouvrent pas entre
    // appareils
    virtual bool bind(cdpui::WebBridge& bridge) = 0;
    // Fait avancer la logique ; `shown` : page affichée, à qui envoyer les états ;
    // `resend` : la page vient de se charger, tout renvoyer
    virtual void update(std::chrono::steady_clock::time_point now, cdpui::WebBridge& bridge,
                        bool shown, bool resend) = 0;
    // Touche reçue de la page affichée
    virtual void key(const std::string& name, bool ctrl, bool shift) = 0;
    virtual bool quitRequested() const = 0;
};

} // namespace cdphost
