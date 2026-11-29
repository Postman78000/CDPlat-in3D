#pragma once

#include <string>

namespace cdpui {

// "m:ss", ou "h:mm:ss" à partir d'une heure
std::string formatDuration(int seconds);

// Texte pour l'afficheur à points : UTF-8 translittéré en ASCII 0x20..0x7E
std::string toLcdAscii(const std::string& utf8);

} // namespace cdpui
