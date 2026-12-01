#pragma once

// Ce que montre l'afficheur d'une façade, d'après le modèle de vue et la mise en
// page : mêmes règles pour la 3D et la 2D. Textes de la matrice de points en
// ASCII

#include "radio_layout.h"
#include "radio/ui/radio_view.h"

#include <string>

namespace radio3d {

struct LcdContent {
    std::string message;     // remplace toute la ligne d'état
    std::string stateLeft;   // mémoire ou position, puis état ou genre
    std::string stateRight;  // format
    std::string stateCenter; // « < 18 / 64 > » (façade à cadran)
    std::string name;
    std::string title;
    std::string details;
};

LcdContent lcdContent(const webradio::RadioView& view, const FacadeLayout& layout);

// Texte pour la matrice de points : translittéré, signes propres à l'afficheur
std::string lcdText(const std::string& utf8);

// « WI-FI · 4 BARRES »
std::string networkLegend(const webradio::RadioView& view, int bars);
// Légende d'une mémoire : genre, abrégé s'il est long (« CLASS. »)
std::string presetLegend(const std::string& genre);

} // namespace radio3d
