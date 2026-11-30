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

    // Répète la requête après chaque échec passager (réseau, 429, 5xx), une fois
    // par délai fourni. Retourne true avec le corps d'une réponse 200.
    static bool fetchWithRetry(const FetchFunction& fetch,
                               const std::vector<std::chrono::milliseconds>& delays,
                               std::string& body, const std::atomic<bool>* cancel);

    // Cache puis réseau. Bloquant ; `cancel` interrompt la requête.
    MusicBrainzDiscInfo queryDiscInfo(const std::string& discId,
                                      const std::atomic<bool>* cancel = nullptr);

private:
    static std::string base64EncodeMusicBrainz(const unsigned char* data, size_t len);
};

#endif // MUSICBRAINZ_CLIENT_HPP
