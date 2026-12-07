#pragma once

// Style de l'égaliseur (core/equalizer.h) le plus proche d'un genre lu dans les étiquettes

#include <string>

namespace cdpusb {

// Indice pour cdp::eqStyleGains ; -1 : genre vide ou sans style voisin
int eqStyleForGenre(const std::string& genre);

} // namespace cdpusb
