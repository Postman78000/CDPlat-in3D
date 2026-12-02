#pragma once

// Ce que montre l'afficheur de la façade USB d'après le modèle de vue (§9.3,
// EF-UI-03) : mêmes règles pour la 3D et la 2D. Textes de la matrice de points en
// ASCII (EF-UI-08)

#include "usb/ui/usb_view.h"

#include <string>
#include <vector>

namespace usbsurf {

enum class Bottom {
    None,
    Spectrum,              // spectre animé
    SpectrumOff,           // spectre éteint
    Progress,              // barre de progression (fraction connue)
    ProgressIndeterminate, // barre de progression sans total
    Bar                    // barre de volume
};

struct LcdFrame {
    bool lit{false};                 // faux en veille : afficheur noir
    std::string stateLeft;           // ligne d'état, à gauche
    std::string stateRight;          // ligne d'état, à droite (temps, format)
    bool blinkState{false};          // temps clignotant en pause
    std::string text;                // ligne principale
    bool scrolls{false};             // défile si trop long
    bool framed{false};              // élément sélectionné, encadré
    Bottom bottom{Bottom::None};
    float fraction{0};               // barre de progression ou de volume
    std::string bottomLeft;          // ligne du bas : témoins, position, invite
    std::string bottomRight;
    bool error{false};
    std::vector<std::string> list;   // lignes autour de la sélection (navigation)
};

LcdFrame lcdFrame(const cdpusb::UsbView& view);

// Texte pour la matrice de points : translittéré, signes propres à l'afficheur
std::string lcdText(const std::string& utf8);

} // namespace usbsurf
