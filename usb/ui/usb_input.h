#pragma once

// Entrée de l'utilisateur adressée à la logique d'écran du lecteur USB. Les trois
// façades (3D, 2D et clavier) produisent les mêmes entrées

#include <string>

namespace cdpusb {

struct UsbInput {
    enum class Type {
        PointerDown,    // text : commande de la touche enfoncée
        PointerUp,      // text : commande relâchée sur la même touche
        PointerCancel,  // appui abandonné
        Volume,         // index : valeur absolue 0 à 100 (curseur)
        Wheel,          // index : lignes, positif vers le bas ; text : « lcd » ou « slider »
        Key,            // text : nom de la touche ; ctrl, shift
        ChooseSource,   // fenêtre de configuration : liste des clés et dossiers
        ManageKeys      // la même, pour renommer ou retirer un dossier ajouté
    };
    Type type{Type::PointerDown};
    std::string text;
    int index{0};
    bool ctrl{false};
    bool shift{false};
};

} // namespace cdpusb
