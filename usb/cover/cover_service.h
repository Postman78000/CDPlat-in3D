#pragma once

// CoverService (§7.1 étape 3, §7.3) : pochette d'un album par le cache commun puis par
// MusicBrainz et Cover Art Archive. Le lecteur USB a sa propre file à priorités (EF-COV-08) :
// l'album en cours d'abord, puis les albums voisins, puis l'enrichissement de toute la
// bibliothèque en tâche de fond (rang 2, issue #24). Un fil de travail ; les entrées/sorties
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
#include <unordered_set>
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
    // Résultat définitif : pochette trouvée, ou absence établie (recherche sans résultat, cache
    // négatif, artiste inconnu). Faux si le réseau a manqué ou si l'adresse de contact manque
    bool settled{false};
    std::string key;          // coverKey(artiste, album)
    std::string cacheName;    // trouvée : nom de base de la pochette dans le cache
    std::string mbTitle;      // informations de MusicBrainz quand une recherche a abouti
    int mbYear{0};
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
    // dans la navigation (au plus 4 gardés, les plus récents). Toujours avant le rang 2
    void request(const CoverAlbum& album, int priority);
    // Rang 2 : enrichissement en tâche de fond, dans l'ordre donné, sans limite de nombre. Ne
    // passe jamais devant une demande de rang 0 ou 1. Un album déjà en attente n'est pas repris
    void requestBackground(const std::vector<CoverAlbum>& albums);
    // Abandonne les demandes de rang 0 et 1 (l'enrichissement continue)
    void clear();
    // Abandonne aussi l'enrichissement en attente
    void clearBackground();
    size_t backgroundPending() const;

    static constexpr int kBackgroundPriority = 2;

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
    // Déclinaisons réduites (128, 256) d'une pochette du cache, créées si elles manquent
    void ensureVariants(const std::string& cacheName, const std::string& image);

    Store* store_;
    std::shared_ptr<IHttpClient> http_;
    CoverServiceOptions options_;
    std::function<void(CoverResult)> onResult_;
    std::string userAgent_;
    bool onlineAllowed_{false};

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Entry> queue_;                     // rangs 0 et 1
    std::deque<CoverAlbum> background_;           // rang 2
    std::unordered_set<std::string> backgroundIds_;
    std::atomic<bool> stopping_{false};
    bool contactNoticeSent_{false};
    std::thread worker_;
};

} // namespace cdpusb
