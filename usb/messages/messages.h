#pragma once

// Textes du lecteur USB (ENF-14) : tous dans usb/ressources/usb_messages_fr.json, embarqué dans
// le programme, pour une traduction ultérieure. Aucune chaîne affichée ne figure dans le code.
// `{nom}` dans un texte : valeur insérée par l'appelant.

#include <initializer_list>
#include <string>
#include <utility>

namespace cdpusb {

using MessageArgs = std::initializer_list<std::pair<const char*, std::string>>;

// Texte de la clé ; à défaut, la clé elle-même (un texte manquant se voit à l'écran et un test
// refuse toute clé absente du fichier)
const std::string& message(const std::string& key);
std::string message(const std::string& key, MessageArgs args);

// Remplace les textes (tests, essai d'une traduction) ; false : JSON invalide, rien n'est changé
bool loadMessages(const std::string& json, std::string& error);
// Rétablit les textes embarqués
void resetMessages();

} // namespace cdpusb
