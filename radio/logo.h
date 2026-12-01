#pragma once

// Icône d'une station (façade 1, §4.9) : téléchargée, vérifiée, convertie au
// besoin et gardée en cache

#include "station.h"
#include "station_directory.h"

#include <filesystem>
#include <string>

namespace webradio {

constexpr size_t kMaxLogoBytes = 512 * 1024;

// Image PNG ou JPEG exploitable tirée d'une réponse (PNG, JPEG, WebP, ou ICO
// contenant un PNG) ; vide sinon
std::string usableImage(const std::string& bytes);

// Cache « directory/<uuid> » puis réseau ; vide : logo généré par la façade
std::string loadLogo(const Station& station, const std::filesystem::path& directory,
                     IHttpClient& http);

} // namespace webradio
