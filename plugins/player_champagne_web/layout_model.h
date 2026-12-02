#pragma once

#include "slider_geometry.h"

#include <string>
#include <vector>

namespace cdpui {

struct ButtonSpec {
    std::string name;
    char keyEvent{'\0'};     // commande envoyée à l'appui
    bool momentary{false};
    bool disabled{false};    // absent de l'interface
};

struct BluetoothCommands {
    char scanInput{'I'};
    char scanOutput{'O'};
    char cancelSelection{'X'};
    char inputPinSubmit{'P'};
    int maxSelectable{26};
};

// Éléments de ressources.json utiles à la logique d'interface
struct LayoutModel {
    std::vector<ButtonSpec> buttons;
    std::vector<std::string> widgetNames;  // tout ce qui peut être touché
    BluetoothCommands bluetooth;
    int equalizerColumns{14};
    int equalizerRows{12};
    bool equalizerStereo{false};
    int popupLines{5};
    SliderGeometry slider;                 // curseur de volume, s'il existe

    const ButtonSpec* button(const std::string& name) const;

    // false si le JSON est invalide
    static bool parse(const std::string& jsonText, LayoutModel& out);
};

} // namespace cdpui
