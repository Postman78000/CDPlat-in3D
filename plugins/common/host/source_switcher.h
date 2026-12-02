#pragma once

// Appareil actif de la mini-chaîne et bascule entre les deux (§3.12, §8.4). Un
// seul est actif à la fois ; le dernier utilisé est enregistré

#include "appliance.h"

#include <filesystem>
#include <string>
#include <vector>

namespace cdphost {

class SourceSwitcher {
public:
    // `appliances` : au moins un ; le premier est celui du tout premier
    // lancement. `requested` (--source) l'emporte sur l'appareil enregistré ;
    // les identifiants inconnus sont ignorés. `stateFile` vide : rien
    // d'enregistré
    SourceSwitcher(std::vector<IAppliance*> appliances, std::filesystem::path stateFile,
                   const std::string& requested = {});

    IAppliance& active() const { return *appliances_[active_]; }
    // L'appareil que la bascule activerait ; nul s'il n'y en a pas d'autre
    IAppliance* other() const;

    // Bascule vers l'autre appareil. Refusée en veille, pendant une bascule en
    // cours ou sans second appareil
    bool requestSwitch();
    // Bascule vers l'appareil d'identifiant `target` (« cd », « radio », « usb »).
    // Refusée en veille, pendant une bascule, pour l'appareil déjà actif ou inconnu
    bool requestSwitch(const std::string& target);
    // Fin de l'animation (immédiatement sans animation)
    void finishSwitch();
    bool switching() const { return switching_; }
    // Appareil quitté par la bascule en cours
    IAppliance* leaving() const { return switching_ ? leaving_ : nullptr; }

private:
    void save() const;

    std::vector<IAppliance*> appliances_;
    std::filesystem::path stateFile_;
    size_t active_{0};
    IAppliance* leaving_{nullptr};
    bool switching_{false};
};

} // namespace cdphost
