#pragma once

// Bande de stations, genres et ordre des pays (§3.2)

#include "config.h"
#include "station.h"

#include <string>
#include <vector>

namespace webradio {

// Premier tag de la station (dans leur ordre) reconnu par la table ; le genre
// par défaut sinon
std::string genreOf(const Station& station, const EngineConfig& config);

// true si le codec annoncé par l'annuaire est pris en charge
bool isKnownCodec(const std::string& codec, bool hls);

struct Zone {
    std::string genre;
    int first{0};   // index dans la bande
    int count{0};
};

struct Band {
    std::string country;
    std::vector<Station> stations;
    std::vector<Zone> zones;   // un genre absent n'a pas de zone

    int size() const { return static_cast<int>(stations.size()); }
    bool empty() const { return stations.empty(); }
    int indexOf(const std::string& uuid) const;   // -1 si absente
};

// Filtre, répartit par genre et range les stations d'un pays
Band composeBand(const std::string& country, const std::vector<Station>& stations,
                 const EngineConfig& config);

// Toutes les stations utilisables d'un pays, sans limite de bande, rangées par nom (sans casse ni
// accents), pour la recherche par les premières lettres
std::vector<Station> composeFullList(const std::vector<Station>& stations,
                                     const EngineConfig& config);
// Clé de comparaison du nom d'une station : minuscules sans accents, sans les caractères
// non alphanumériques de tête (« « Radio » -> « radio »)
std::string searchKey(const std::string& name);

struct Country {
    std::string code;
    std::string name;      // en français
    int stationCount{0};
};

// France, États-Unis et Royaume-Uni en tête, toujours présents ; puis les autres
// pays ayant des stations, par ordre alphabétique sans accent ni casse
std::vector<Country> orderCountries(const std::vector<Country>& countries);

// Nom français d'un code ISO 3166-1 alpha-2 ; vide si inconnu
std::string frenchCountryName(const std::string& code);
// Tous les pays connus, avec leur nom français (sans nombre de stations)
const std::vector<Country>& knownCountries();

} // namespace webradio
