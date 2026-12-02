#pragma once

// CoverService (§7.1 étape 3, §7.3) : pochette d'un album par le cache commun puis par
// MusicBrainz et Cover Art Archive. Le lecteur USB a sa propre file à priorités (EF-COV-08) :
// l'album en cours d'abord, puis les albums voisins. Un fil de travail ; les entrées/sorties
// et le réseau n'ont jamais lieu sur le fil de rendu. Jamais d'appel réel depuis les tests.

#include "http.h"
#include "mb_search.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdpusb {

class Store;

struct CoverAlbum {
    std::string id;           // identité de l'album pour l'appelant (clé d'album)
    std::string artist;
    std::string album;
    int year{0};
    int trackCount{0};
    std::vector<std::string> titles;
};

enum class CoverOutcome {
    Found,        // `image` contient la pochette
    None,         // pas de pochette : artiste inconnu, introuvable, ou recherche en ligne impossible
    Offline       // le réseau a manqué : retenté à la prochaine demande (EF-COV-07)
};

struct CoverResult {
    std::string albumId;
    int priority{0};
    CoverOutcome outcome{CoverOutcome::None};
    std::string image;        // PNG ou JPEG
    bool fromCache{false};
    // La recherche en ligne est désactivée faute d'adresse de contact (EF-COV-10) ; signalé
    // une fois par service
    bool contactRequired{false};
};

struct CoverServiceOptions {
    std::filesystem::path cacheDir;            // vide : le cache de l'application
    std::string contact;                       // vide ou invalide : pas de recherche en ligne
    std::string version{"0"};
    std::string musicBrainzServer;             // vide : CDPLAT_IN3D_MUSICBRAINZ_SERVER, sinon musicbrainz.org
    std::string coverArtServer;                // vide : CDPLAT_IN3D_COVERART_SERVER, sinon coverartarchive.org
    std::vector<std::chrono::milliseconds> backoff{std::chrono::seconds(2), std::chrono::seconds(4),
                                                   std::chrono::seconds(8)};
    std::chrono::seconds negativeTtl{30LL * 24 * 3600};    // cache négatif de 30 jours
    std::function<int64_t()> clock;            // secondes depuis 1970 ; vide : l'horloge du système
};

class CoverService {
public:
    // `store` peut être nul (pas de cache négatif)
    CoverService(Store* store, std::shared_ptr<IHttpClient> http, CoverServiceOptions options,
                 std::function<void(CoverResult)> onResult);
    ~CoverService();
    CoverService(const CoverService&) = delete;
    CoverService& operator=(const CoverService&) = delete;

    // `priority` 0 : album en cours (seule la dernière demande de ce rang reste) ; 1 : voisin
    // dans la navigation (au plus 4 gardés, les plus récents)
    void request(const CoverAlbum& album, int priority);
    // Abandonne tout ce qui attend
    void clear();

    static constexpr size_t kMaxNeighbours = 4;

private:
    struct Entry {
        CoverAlbum album;
        int priority{0};
    };

    void run();
    CoverResult resolve(const Entry& entry);
    // Image de Cover Art Archive pour la cible ; vide + `transient` selon l'échec
    std::string download(const CoverTarget& target, bool& transient);

    Store* store_;
    std::shared_ptr<IHttpClient> http_;
    CoverServiceOptions options_;
    std::function<void(CoverResult)> onResult_;
    std::string userAgent_;
    bool onlineAllowed_{false};

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Entry> queue_;
    std::atomic<bool> stopping_{false};
    bool contactNoticeSent_{false};
    std::thread worker_;
};

} // namespace cdpusb
