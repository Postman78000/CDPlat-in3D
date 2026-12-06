#pragma once

#include <functional>
#include <string>

namespace cdpui {

// "m:ss", ou "h:mm:ss" à partir d'une heure
std::string formatDuration(int seconds);

// Texte pour l'afficheur à points : UTF-8 translittéré en ASCII 0x20..0x7E
std::string toLcdAscii(const std::string& utf8);

// Tronque `text` (UTF-8) pour que sa largeur mesurée par `width`, points de suspension « … »
// compris, ne dépasse pas `maxWidth`. Le texte qui tient est rendu tel quel ; la coupure tombe
// toujours entre deux caractères et les espaces avant « … » sont retirés. La taille de police
// n'intervient pas : l'appelant mesure à sa taille fixe (liste des pistes, B4)
std::string ellipsizeToWidth(const std::string& text, float maxWidth,
                             const std::function<float(const std::string&)>& width);

} // namespace cdpui
