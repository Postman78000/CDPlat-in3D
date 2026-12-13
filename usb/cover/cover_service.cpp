#include "cover_service.h"

#include "image_reduce.h"
#include "plugins/common/cover_art_service.h"
#include "plugins/common/online/cover_index.h"
#include "core/platform_paths.h"
#include "usb/store/store.h"

#include <algorithm>
#include <cstdlib>

namespace fs = std::filesystem;

namespace cdpusb {

namespace {

std::string serverFrom(const std::string& configured, const char* variable, const char* fallback) {
    if (!configured.empty()) {
        return configured;
    }
    const char* value = std::getenv(variable);
    return value && value[0] ? value : fallback;
}

} // namespace

CoverService::CoverService(Store* store, std::shared_ptr<IHttpClient> http, CoverServiceOptions options,
                           std::function<void(CoverResult)> onResult)
    : store_(store), http_(std::move(http)), options_(std::move(options)), onResult_(std::move(onResult)) {
    if (options_.cacheDir.empty()) {
        options_.cacheDir = cdp::cacheDir();
    }
    std::error_code ignored;
    fs::create_directories(options_.cacheDir, ignored);
    options_.musicBrainzServer =
        serverFrom(options_.musicBrainzServer, "CDPLAT_IN3D_MUSICBRAINZ_SERVER", "https://musicbrainz.org");
    options_.coverArtServer =
        serverFrom(options_.coverArtServer, "CDPLAT_IN3D_COVERART_SERVER", "https://coverartarchive.org");
    // Sans adresse de contact valide, MusicBrainz n'est pas interrogé (EF-COV-10)
    onlineAllowed_ = validContact(options_.contact);
    if (onlineAllowed_) {
        userAgent_ = makeUserAgent(options_.version, options_.contact);
    }
    if (!options_.clock) {
        options_.clock = [] {
            return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                                            std::chrono::system_clock::now().time_since_epoch())
                                            .count());
        };
    }
    worker_ = std::thread(&CoverService::run, this);
}

CoverService::~CoverService() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wake_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CoverService::request(const CoverAlbum& album, int priority) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        // Un même album n'attend qu'une fois, au meilleur rang demandé
        const auto same = std::find_if(queue_.begin(), queue_.end(),
                                       [&](const Entry& e) { return e.album.id == album.id; });
        if (same != queue_.end()) {
            if (priority >= same->priority) {
                return;
            }
            queue_.erase(same);
        }
        if (priority <= 0) {
            // Seule la dernière demande de l'album en cours reste
            queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
                                        [](const Entry& e) { return e.priority <= 0; }),
                         queue_.end());
            queue_.push_front(Entry{album, 0});
        } else {
            queue_.push_back(Entry{album, priority});
            size_t neighbours = 0;
            for (const Entry& e : queue_) {
                neighbours += e.priority > 0 ? 1 : 0;
            }
            // Les plus récents sont gardés
            while (neighbours > kMaxNeighbours) {
                const auto oldest = std::find_if(queue_.begin(), queue_.end(),
                                                 [](const Entry& e) { return e.priority > 0; });
                queue_.erase(oldest);
                --neighbours;
            }
        }
    }
    wake_.notify_all();
}

void CoverService::requestBackground(const std::vector<CoverAlbum>& albums) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const CoverAlbum& album : albums) {
            if (backgroundIds_.insert(album.id).second) {
                background_.push_back(album);
            }
        }
    }
    wake_.notify_all();
}

void CoverService::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.clear();
}

void CoverService::clearBackground() {
    std::lock_guard<std::mutex> lock(mutex_);
    background_.clear();
    backgroundIds_.clear();
}

size_t CoverService::backgroundPending() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return background_.size();
}

void CoverService::run() {
    for (;;) {
        Entry entry;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stopping_ || !queue_.empty() || !background_.empty(); });
            if (stopping_) {
                return;
            }
            // Les rangs 0 et 1 d'abord : l'enrichissement ne passe jamais devant
            if (!queue_.empty()) {
                entry = queue_.front();
                queue_.pop_front();
            } else {
                entry = Entry{std::move(background_.front()), kBackgroundPriority};
                background_.pop_front();
                backgroundIds_.erase(entry.album.id);
            }
        }
        CoverResult result = resolve(entry);
        if (!stopping_ && onResult_) {
            onResult_(std::move(result));
        }
    }
}

std::string CoverService::download(const CoverTarget& target, bool& transient) {
    transient = false;
    const std::string root = options_.coverArtServer + (target.releaseGroup ? "/release-group/" : "/release/") +
                             target.mbid;
    HttpRequest request;
    request.userAgent = userAgent_;
    request.maxBytes = 20u * 1024 * 1024;                   // EF-COV-04
    // La miniature de 500 pixels, puis l'image entière si elle n'existe pas (404)
    for (const char* suffix : {"/front-500", "/front"}) {
        if (stopping_) {
            transient = true;
            return {};
        }
        request.url = root + suffix;
        const HttpResponse response = http_->get(request, &stopping_);
        if (response.status == 200) {
            return response.body;
        }
        if (response.status != 404) {
            transient = true;                              // réseau, 503… : pas de cache négatif
            return {};
        }
    }
    return {};
}

void CoverService::ensureVariants(const std::string& cacheName, const std::string& image) {
    for (const int side : kCoverSides) {
        if (side >= kStoredCoverSide || stopping_) {
            continue;
        }
        const fs::path base = options_.cacheDir / coverVariantName(cacheName, side);
        std::error_code ignored;
        fs::path png = base;
        png += ".png";
        fs::path jpg = base;
        jpg += ".jpg";
        if (fs::exists(png, ignored) || fs::exists(jpg, ignored)) {
            continue;
        }
        const std::string small = reduceCoverBytes(image, side);
        if (!small.empty()) {
            cdpui::CoverArtService::saveCover(base, small);
        }
    }
}

CoverResult CoverService::resolve(const Entry& entry) {
    CoverResult result;
    result.albumId = entry.album.id;
    result.priority = entry.priority;
    const CoverAlbum& album = entry.album;
    const std::string key = cdp::coverKey(album.artist, album.album);
    result.key = key;

    // 1. Cache commun avec le lecteur de CD : avant toute requête réseau (EF-COV-06)
    cdp::CoverIndex index(options_.cacheDir / "cover_index.json");
    const std::string known = index.lookup(key);
    if (!known.empty()) {
        std::string image = cdpui::CoverArtService::loadCachedCover(options_.cacheDir / known);
        if (!image.empty()) {
            ensureVariants(known, image);
            result.outcome = CoverOutcome::Found;
            result.image = std::move(image);
            result.fromCache = true;
            result.settled = true;
            result.cacheName = known;
            return result;
        }
    }
    // Aucune recherche en ligne pour « Artiste inconnu » (§7.1)
    if (isUnknownArtist(album.artist) || album.album.empty()) {
        result.settled = true;
        return result;
    }
    // 2. Cache négatif
    const int64_t now = options_.clock();
    if (store_ && store_->coverMissActive(key, now)) {
        result.settled = true;
        return result;
    }
    // 3. Adresse de contact (EF-COV-10)
    if (!onlineAllowed_) {
        std::lock_guard<std::mutex> lock(mutex_);
        result.contactRequired = !contactNoticeSent_;
        contactNoticeSent_ = true;
        return result;
    }
    // 4. MusicBrainz puis Cover Art Archive
    MusicBrainzSettings settings;
    settings.server = options_.musicBrainzServer;
    settings.userAgent = userAgent_;
    settings.backoff = options_.backoff;
    settings.cancel = &stopping_;
    AlbumQuery query;
    query.artist = album.artist;
    query.album = album.album;
    query.year = album.year;
    query.trackCount = album.trackCount;
    query.titles = album.titles;
    const SearchResult search = findCover(*http_, settings, query);
    if (search.status == SearchStatus::Transient) {
        result.outcome = CoverOutcome::Offline;
        return result;
    }
    bool transient = false;
    std::string image;
    if (search.status == SearchStatus::Found) {
        image = reduceCoverBytes(download(search.target, transient));
        if (transient) {
            result.outcome = CoverOutcome::Offline;
            return result;
        }
        if (!image.empty()) {
            image = cdpui::CoverArtService::saveCover(options_.cacheDir / search.target.cacheName(), image);
        }
        if (!image.empty()) {
            index.record(key, search.target.cacheName());
            if (store_) {
                store_->clearCoverMiss(key);
            }
            ensureVariants(search.target.cacheName(), image);
            result.outcome = CoverOutcome::Found;
            result.image = std::move(image);
            result.settled = true;
            result.cacheName = search.target.cacheName();
            result.mbTitle = search.title;
            result.mbYear = search.year;
            return result;
        }
    }
    // Aucune pochette : cache négatif de 30 jours (jamais après un échec dû au réseau)
    if (store_) {
        store_->setCoverMiss(key, now + options_.negativeTtl.count());
    }
    result.settled = true;
    return result;
}

} // namespace cdpusb
