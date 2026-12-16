#pragma once

// Lecteur de CD <-> contrat : sa vue vers l'état d'écran, les commandes vers ses entrées

#include "plugins/player_champagne_web/ui_controller.h"
#include "style/contrat/contract.h"

#include <nlohmann/json.hpp>

#include <vector>

namespace cdpstyle {

// Ce que l'hôte fournit en plus de la vue du contrôleur
struct CdExtras {
    std::vector<int> spectrum;
    Picture cover;
    bool shuffle{false};
    bool repeat{false};
};

ScreenState cdState(const nlohmann::json& view, const cdpui::CdDisc& disc, const CdExtras& extras = {});

// Une commande que le lecteur n'a pas ne donne aucune entrée
std::vector<cdpui::UiInput> cdInputs(const Command& command, const ScreenState& state);

} // namespace cdpstyle
