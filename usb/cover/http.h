#pragma once

// Accès HTTP du service de pochettes (§7). Une interface étroite, pour que les tests
// remplacent le réseau par des réponses enregistrées : aucun appel réel n'est fait depuis les
// tests (§12)

#include <atomic>
#include <memory>
#include <string>

namespace cdpusb {

struct HttpRequest {
    std::string url;
    std::string userAgent;
    std::string accept;                       // vide : aucun en-tête Accept
    size_t maxBytes{20u * 1024 * 1024};       // au-delà, la réponse est abandonnée (EF-COV-04)
};

struct HttpResponse {
    long status{0};           // 0 : pas de réponse (réseau indisponible, délai, annulation)
    std::string body;
};

class IHttpClient {
public:
    virtual ~IHttpClient() = default;
    // Bloquant ; suit les redirections (307 de Cover Art Archive). `cancel` vrai : abandon
    virtual HttpResponse get(const HttpRequest& request, const std::atomic<bool>* cancel) = 0;
};

// Client réel (libcurl)
std::unique_ptr<IHttpClient> makeCurlClient();

} // namespace cdpusb
