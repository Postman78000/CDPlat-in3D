#pragma once

// Annuaire Radio Browser : miroirs, requêtes, cache local (§3.1). Aucune donnée
// personnelle n'est envoyée : le User-Agent est générique (règle 4)

#include "band.h"
#include "config.h"
#include "station.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace webradio {

const char* userAgent();   // « CDPlat-in3D-WebRadio/<version> »

class IHttpClient {
public:
    virtual ~IHttpClient() = default;
    // GET en au plus `timeoutS` secondes et `maxBytes` octets. true : réponse 2xx
    virtual bool get(const std::string& url, std::string& body, std::string& error,
                     long timeoutS = 10, size_t maxBytes = 8 * 1024 * 1024) = 0;
};

// libcurl. `cancel` vrai interrompt la requête en cours
std::unique_ptr<IHttpClient> makeCurlClient(const std::atomic<bool>* cancel = nullptr);

// Serveurs de l'annuaire : résolution de all.api.radio-browser.info, ordre tiré
// au hasard
std::vector<std::string> resolveMirrors();

enum class Source { None, Network, Cache, StaleCache };

class StationDirectory {
public:
    using Mirrors = std::function<std::vector<std::string>()>;

    // `cacheDir` : dossier « webradio » du cache. `mirrors` : adresses de base
    // des serveurs (« https://nom »), resolveMirrors() par défaut
    StationDirectory(IHttpClient& http, std::filesystem::path cacheDir,
                     const EngineConfig& config, Mirrors mirrors = {});

    // Stations brutes d'un pays : cache de moins de cacheHours, sinon réseau,
    // sinon cache quel que soit son âge. Source::None : rien de disponible
    Source stations(const std::string& country, std::vector<Station>& out, std::string& error);
    Source countries(std::vector<Country>& out, std::string& error);
    Source band(const std::string& country, Band& out, std::string& error);
    // Toutes les stations utilisables du pays (recherche par nom), rangées par nom. Cache et
    // réseau comme stations(), mais sans la limite des 500 plus écoutées
    Source fullList(const std::string& country, std::vector<Station>& out, std::string& error);
    // Adresse à jour d'une station dont le flux ne répond plus
    bool refresh(const std::string& uuid, Station& out, std::string& error);
    // Compte des écoutes, sans effet si compter_ecoutes est faux
    void countClick(const std::string& uuid);

private:
    bool request(const std::string& path, std::string& body, std::string& error,
                 size_t maxBytes = 8 * 1024 * 1024);
    Source cached(const std::string& file, const std::string& path, nlohmann::json& out,
                  std::string& error, size_t maxBytes = 8 * 1024 * 1024);

    IHttpClient& http_;
    std::filesystem::path cacheDir_;
    EngineConfig config_;
    Mirrors mirrors_;
    std::vector<std::string> servers_;
};

// Lecture des réponses de l'annuaire ; les éléments inexploitables sont ignorés
std::vector<Station> parseStations(const nlohmann::json& response);
std::vector<Country> parseCountries(const nlohmann::json& response);

} // namespace webradio
