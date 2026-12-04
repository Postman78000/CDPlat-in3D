#pragma once

// Raccourcis clavier des trois appareils (EF-DIV-02) : commun/clavier.json associe, par appareil
// puis par contexte (principal, navigation, saisie, fenêtre surgissante…), une commande à une
// liste de touches. Les noms de touches sont ceux de KeyboardEvent.key. Classes de touches :
//   @lettre        une lettre minuscule a-z
//   @alphanum      une lettre ou un chiffre
//   @chiffre_1_8   un chiffre de 1 à 8
// Le contrôleur exécute la commande ; la table ne dit que « quelle touche, dans quel contexte ».

#include <string>

namespace cdpack {

// Commande liée à `key` (déjà mise en minuscule si c'est un seul caractère) dans le contexte de
// l'appareil (« cd », « tuner », « usb »). Chaîne vide : aucune liaison
std::string keyCommand(const std::string& device, const std::string& context, const std::string& key);

} // namespace cdpack
