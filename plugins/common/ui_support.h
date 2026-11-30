#pragma once

// Petits services partagés par les deux interfaces (2D et 3D)

#include <filesystem>
#include <string>

namespace cdpui {

std::string readTextFile(const std::filesystem::path& path);

// --webroot (CDPLAT_IN3D_WEBROOT), sinon les emplacements standard.
// `marker` : fichier qui doit s'y trouver. Vide si introuvable.
std::filesystem::path findResourceRoot(const std::filesystem::path& marker);

// Adresse de la sortie Bluetooth préférée, vide si inconnue
std::string preferredOutputDevice();
bool saveInputPin(const std::string& pin);

} // namespace cdpui
