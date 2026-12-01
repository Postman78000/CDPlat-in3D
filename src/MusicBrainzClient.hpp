#ifndef MUSICBRAINZ_CLIENT_HPP
#define MUSICBRAINZ_CLIENT_HPP

#include "CDToc.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

struct MusicBrainzDiscInfo {
    std::string discId;                    // MusicBrainz Disc ID (28 caractères)
    std::string artist;
    std::string album;
    std::vector<std::string> trackTitles;  // UTF-8
    std::string releaseId;
    bool found{false};
};

// État d'une recherche en ligne qui n'a pas (encore) abouti
enum class MusicBrainzStatus {
    None = 0,
    Searching,     // première requête en cours
    Unreachable,   // échecs qui durent ; la recherche continue
    UnknownDisc,   // le service ne connaît pas ce disque
    Rejected       // requête refusée : inutile de la répéter
};

// Disc ID, interrogation de l'API MusicBrainz ws/2 (JSON) et cache local
class MusicBrainzClient {
public:
    // Disc ID de la TOC : libdiscid si disponible, sinon calcul interne
    static std::string calculateDiscId(const MusicBrainzToc& toc);

    // Calcul interne (SHA-1 puis base64 MusicBrainz)
    static std::string calculateDiscIdInternal(const MusicBrainzToc& toc);

    // Analyse une réponse /ws/2/discid/<id>?inc=artist-credits+recordings
    static bool parseResponse(const std::string& body, const std::string& discId,
                              MusicBrainzDiscInfo& info);

    static bool loadFromCache(const std::string& discId, MusicBrainzDiscInfo& info);
    static void saveToCache(const MusicBrainzDiscInfo& info);

    // Une requête HTTP : statut reçu, ou 0 sans réponse (erreur réseau)
    using FetchFunction = std::function<long(std::string& body)>;

    // Appelée après chaque échec : statut reçu, et true si un essai suivra
    using FailureFunction = std::function<void(long status, bool willRetry)>;

    // Répète la requête après chaque échec passager (réseau, 429, 5xx), une fois
    // par délai fourni, ou sans fin avec le dernier délai si `repeatLastDelay`
    // (seul `cancel` arrête alors la boucle). Retourne true avec le corps d'une
    // réponse 200.
    static bool fetchWithRetry(const FetchFunction& fetch,
                               const std::vector<std::chrono::milliseconds>& delays,
                               std::string& body, const std::atomic<bool>* cancel,
                               bool repeatLastDelay = false,
                               const FailureFunction& onFailure = {});

    // Appelée à chaque changement d'état d'une recherche en ligne
    using StatusFunction = std::function<void(MusicBrainzStatus status)>;

    // Cache puis réseau. Bloquant. Avec `cancel`, les échecs passagers sont
    // réessayés jusqu'à la réponse ou l'annulation ; sans `cancel`, la
    // recherche s'arrête après quelques essais.
    MusicBrainzDiscInfo queryDiscInfo(const std::string& discId,
                                      const std::atomic<bool>* cancel = nullptr,
                                      const StatusFunction& onStatus = {});

private:
    static std::string base64EncodeMusicBrainz(const unsigned char* data, size_t len);
};

#endif // MUSICBRAINZ_CLIENT_HPP
