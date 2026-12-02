// Pochettes en ligne : recherche MusicBrainz, Cover Art Archive, cache commun et négatif, file à
// priorités, file unique des requêtes. Le réseau est remplacé par des réponses enregistrées
// (tests/data/usb/musicbrainz) : aucun appel réel. Exigences couvertes : EF-COV-02 à 10
#include "test_check.h"

#include "plugins/common/cover_art_service.h"
#include "plugins/common/online/cover_index.h"
#include "plugins/common/online/request_gate.h"
#include "usb/cover/cover_service.h"
#include "usb/cover/image_reduce.h"
#include "usb/cover/mb_search.h"
#include "usb/store/store.h"

// Copies privées du décodeur et de l'encodeur d'images (comme dans test_usb_controller)
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace cdpusb;
using Clock = std::chrono::steady_clock;

namespace {

fs::path tempDir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / (std::string("cdp-covsvc-") + name);
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);
    return dir;
}

std::string fixture(const char* name) {
    std::ifstream in(fs::path(CDP_TEST_DATA) / "musicbrainz" / name, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    CHECK(!content.str().empty());
    return content.str();
}

std::string urlDecode(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size()) {
            out.push_back(static_cast<char>(std::stoi(text.substr(i + 1, 2), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

void appendBytes(void* context, void* data, int size) {
    static_cast<std::string*>(context)->append(static_cast<const char*>(data), static_cast<size_t>(size));
}

// Image d'essai : dégradé, en PNG ou JPEG
std::string makeImage(int width, int height, bool jpeg) {
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            unsigned char* p = &pixels[(static_cast<size_t>(y) * width + x) * 3];
            p[0] = static_cast<unsigned char>(x * 255 / std::max(1, width - 1));
            p[1] = static_cast<unsigned char>(y * 255 / std::max(1, height - 1));
            p[2] = 90;
        }
    }
    std::string out;
    if (jpeg) {
        stbi_write_jpg_to_func(appendBytes, &out, width, height, 3, pixels.data(), 90);
    } else {
        stbi_write_png_to_func(appendBytes, &out, width, height, 3, pixels.data(), width * 3);
    }
    return out;
}

bool dimensions(const std::string& bytes, int& width, int& height) {
    int channels = 0;
    return stbi_info_from_memory(reinterpret_cast<const unsigned char*>(bytes.data()),
                                 static_cast<int>(bytes.size()), &width, &height, &channels) != 0;
}

// Réseau remplacé : réponses par morceau d'adresse (décodée), dans l'ordre pour chaque route
class FakeHttp : public IHttpClient {
public:
    struct Call {
        std::string url;
        std::string userAgent;
        std::string accept;
        Clock::time_point at;
    };
    struct Route {
        std::string contains;
        std::vector<HttpResponse> replies;
        size_t next{0};
        int hits{0};
    };

    void on(const std::string& contains, std::vector<HttpResponse> replies) {
        std::lock_guard<std::mutex> lock(mutex_);
        // Les routes ajoutées en dernier priment : un test précise le comportement par défaut
        routes_.insert(routes_.begin(), {contains, std::move(replies), 0, 0});
    }
    void ok(const std::string& contains, const std::string& body) { on(contains, {{200, body}}); }

    HttpResponse get(const HttpRequest& request, const std::atomic<bool>*) override {
        std::function<void()> hook;
        HttpResponse reply;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            const std::string url = urlDecode(request.url);
            calls_.push_back({url, request.userAgent, request.accept, Clock::now()});
            bool matched = false;
            for (Route& route : routes_) {
                // « $texte » : l'adresse se termine par ce texte
                const bool suffix = !route.contains.empty() && route.contains[0] == '$';
                const std::string wanted = suffix ? route.contains.substr(1) : route.contains;
                const bool matches = suffix ? url.size() >= wanted.size() &&
                                                  url.compare(url.size() - wanted.size(), wanted.size(), wanted) == 0
                                            : url.find(wanted) != std::string::npos;
                if (!matches) {
                    continue;
                }
                reply = route.replies[std::min(route.next, route.replies.size() - 1)];
                ++route.next;
                ++route.hits;
                matched = true;
                break;
            }
            if (!matched) {
                // Une recherche sans résultat ; une image absente
                reply = url.find("/ws/2/") != std::string::npos ? HttpResponse{200, "{\"count\":0}"}
                                                              : HttpResponse{404, ""};
            }
            hook = first_ && calls_.size() == 1 ? hold_ : std::function<void()>();
        }
        if (hook) {
            hook();
        }
        return reply;
    }

    // Retient la première requête jusqu'à ce que le test la libère
    void holdFirst(std::function<void()> hold) {
        std::lock_guard<std::mutex> lock(mutex_);
        hold_ = std::move(hold);
        first_ = true;
    }

    std::vector<Call> calls() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return calls_;
    }
    size_t count() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return calls_.size();
    }
    // Nombre d'appels dont l'adresse contient ce texte
    size_t countContaining(const std::string& text) const {
        std::lock_guard<std::mutex> lock(mutex_);
        return static_cast<size_t>(std::count_if(calls_.begin(), calls_.end(), [&](const Call& c) {
            return c.url.find(text) != std::string::npos;
        }));
    }

private:
    mutable std::mutex mutex_;
    std::vector<Route> routes_;
    std::vector<Call> calls_;
    std::function<void()> hold_;
    bool first_{false};
};

MusicBrainzSettings settingsFor() {
    MusicBrainzSettings s;
    s.server = "http://fake";
    s.userAgent = makeUserAgent("9.9", "moi@exemple.org");
    s.backoff = {std::chrono::milliseconds(1), std::chrono::milliseconds(1), std::chrono::milliseconds(1)};
    return s;
}

AlbumQuery kindOfBlue() {
    AlbumQuery q;
    q.artist = "Miles Davis";
    q.album = "Kind of Blue";
    q.year = 1959;
    q.trackCount = 5;
    q.titles = {"So What", "Freddie Freeloader", "Blue in Green", "All Blues", "Flamenco Sketches"};
    return q;
}

// ------------------------------------------------------------------ éléments purs
void testHelpers() {
    CHECK(luceneEscape("AC/DC: Live (1991)") == "AC\\/DC\\: Live \\(1991\\)");
    CHECK(luceneEscape("a+b-c&&d||e!f") == "a\\+b\\-c\\&\\&d\\|\\|e\\!f");
    CHECK(luceneEscape("^~*?\"[]{}\\") == "\\^\\~\\*\\?\\\"\\[\\]\\{\\}\\\\");
    CHECK(urlEncode("a b&c=\xC3\xA9") == "a%20b%26c%3D%C3%A9");
    CHECK(stripEditionSuffix("Kind of Blue (Deluxe Edition)") == "Kind of Blue");
    CHECK(stripEditionSuffix("Rumours (Remastered)") == "Rumours");
    CHECK(stripEditionSuffix("Abbey Road [Disc 1]") == "Abbey Road");
    CHECK(stripEditionSuffix("Nevermind (Remastered) [Deluxe Edition]") == "Nevermind");
    CHECK(stripEditionSuffix("Live (At The Roxy)") == "Live (At The Roxy)");      // pas une édition
    CHECK(stripEditionSuffix("(Remastered)") == "(Remastered)");                 // jamais vide
    CHECK(similarity("Kind of Blue", "kind of blue") == 1.0);
    CHECK(similarity("Beyonc\xC3\xA9", "Beyonce") == 1.0);
    CHECK(similarity("abc", "xyz") == 0.0);
    CHECK(similarity("", "") == 1.0);
    CHECK(similarity("Kind of Blue", "Kind of Blu") > 0.9);
    CHECK(isVariousArtists("Artistes divers") && isVariousArtists("Various Artists") && !isVariousArtists("Miles Davis"));
    CHECK(isUnknownArtist("Artiste inconnu") && isUnknownArtist("") && !isUnknownArtist("Alice"));
    CHECK(makeUserAgent("1.0", "f@exemple.fr") == "CDPlat-in3D/1.0 ( f@exemple.fr )");
    CHECK(validContact("nom@domaine.fr") && validContact("a.b+c@sous.domaine.org"));
    CHECK(!validContact("") && !validContact("sans-arobase") && !validContact("a@b") && !validContact("@d.fr"));
    CHECK(!validContact("n@d.fr ") && !validContact("n o@d.fr") && !validContact("n@d.\x01" "fr") && !validContact("a@@d.fr"));
    CHECK(!validContact("n@.fr") && !validContact("n@d.") && !validContact(std::string(300, 'a') + "@d.fr"));
}

void testReduce() {
    // PNG trop grand : réduit sans déformation
    int w = 0, h = 0;
    std::string reduced = reduceCoverBytes(makeImage(1024, 800, false));
    CHECK(dimensions(reduced, w, h) && w == 512 && h == 400);
    CHECK(reduced.compare(1, 3, "PNG") == 0);
    // JPEG : reste un JPEG
    reduced = reduceCoverBytes(makeImage(1000, 500, true));
    CHECK(dimensions(reduced, w, h) && w == 512 && h == 256);
    CHECK(static_cast<unsigned char>(reduced[0]) == 0xFF && static_cast<unsigned char>(reduced[1]) == 0xD8);
    // Assez petite : rendue telle quelle
    const std::string small = makeImage(300, 300, false);
    CHECK(reduceCoverBytes(small) == small);
    // Autre format : rendu tel quel (le cache convertit le WebP)
    const std::string webp = std::string("RIFF\0\0\0\0WEBPVP8 ", 16);
    CHECK(reduceCoverBytes(webp) == webp);
    // Dimensions démesurées : refusée avant tout décodage
    std::string huge("\x89PNG\r\n\x1a\n", 8);
    const unsigned char ihdr[] = {0, 0, 0, 13, 'I', 'H', 'D', 'R', 0, 0, 0x23, 0x28, 0, 0, 0x23, 0x28, 8, 2, 0, 0, 0, 0, 0, 0, 0};
    huge.append(reinterpret_cast<const char*>(ihdr), sizeof(ihdr));
    CHECK(reduceCoverBytes(huge).empty());
    CHECK(reduceCoverBytes(std::string("\x89PNG\r\n\x1a\n" "xxxxxxxx", 16)).empty());   // illisible
}

// ------------------------------------------------------------------ recherche
void testSearchBasics() {
    FakeHttp http;
    http.ok("/release-group/?query=releasegroup:\"Kind of Blue\" AND artist:\"Miles Davis\"", fixture("rg_kind_of_blue.json"));
    const SearchResult r = findCover(http, settingsFor(), kindOfBlue());
    CHECK(r.status == SearchStatus::Found);
    CHECK(r.target.releaseGroup && r.target.mbid == "rg-kob-0002");        // pas l'homonyme, pas le single
    CHECK(r.target.cacheName() == "cover_rg-rg-kob-0002");
    CHECK(r.requests == 1);
    const auto calls = http.calls();
    CHECK(calls.size() == 1);
    CHECK(calls[0].url == "http://fake/ws/2/release-group/?query=releasegroup:\"Kind of Blue\" AND "
                          "artist:\"Miles Davis\"&fmt=json&limit=10");
    CHECK(calls[0].userAgent == "CDPlat-in3D/9.9 ( moi@exemple.org )");   // EF-COV-05
    CHECK(calls[0].accept == "application/json");
}

void testSearchEditionAndEscape() {
    FakeHttp http;
    http.ok("/release-group/?query=", fixture("rg_kind_of_blue.json"));
    AlbumQuery q = kindOfBlue();
    q.album = "Kind of Blue (Deluxe Edition)";
    CHECK(findCover(http, settingsFor(), q).status == SearchStatus::Found);
    CHECK(http.calls()[0].url.find("Deluxe") == std::string::npos);        // suffixe retiré
    // Caractères spéciaux : échappés pour Lucene, puis encodés pour l'URL
    FakeHttp special;
    AlbumQuery s;
    s.artist = "AC/DC";
    s.album = "Back in Black: (Live)";
    findCover(special, settingsFor(), s);
    const std::string first = special.calls()[0].url;
    CHECK(first.find("releasegroup:\"Back in Black\\: \\(Live\\)\"") != std::string::npos);
    CHECK(first.find("artist:\"AC\\/DC\"") != std::string::npos);
    // L'adresse envoyée ne contient aucun caractère brut à encoder
    class Raw : public IHttpClient {
    public:
        std::string url;
        HttpResponse get(const HttpRequest& r, const std::atomic<bool>*) override {
            url = r.url;
            return {200, "{}"};
        }
    } recorder;
    findCover(recorder, settingsFor(), s);
    CHECK(recorder.url.find(' ') == std::string::npos && recorder.url.find('"') == std::string::npos);
    CHECK(recorder.url.find("%22") != std::string::npos);
}

void testSearchRelease() {
    // Groupe sans résultat : la requête sur les sorties choisit celle qui a le bon nombre de pistes
    FakeHttp http;
    http.ok("/release-group/?query=releasegroup:\"Kind of Blue\" AND", fixture("rg_empty.json"));
    http.ok("/release/?query=release:\"Kind of Blue\" AND", fixture("release_kind_of_blue.json"));
    const SearchResult r = findCover(http, settingsFor(), kindOfBlue());
    CHECK(r.status == SearchStatus::Found);
    CHECK(!r.target.releaseGroup && r.target.mbid == "rel-kob-0001");      // 5 pistes
    CHECK(r.target.cacheName() == "cover_rel-kob-0001");
    CHECK(r.requests == 2);
}

void testSearchWidened() {
    // (b) album seul, l'artiste étant filtré localement
    FakeHttp http;
    http.ok("/release-group/?query=releasegroup:\"Kind of Blue\" AND", fixture("rg_empty.json"));
    http.ok("/release/?query=", fixture("release_empty.json"));
    http.ok("~", fixture("rg_empty.json"));
    http.ok("/release-group/?query=releasegroup:\"Kind of Blue\"&fmt", fixture("rg_album_only_kind_of_blue.json"));
    const SearchResult r = findCover(http, settingsFor(), kindOfBlue());
    CHECK(r.status == SearchStatus::Found && r.target.mbid == "rg-kob-0002");
    CHECK(r.requests == 4);
    const auto calls = http.calls();
    CHECK(calls[2].url.find("releasegroup:(Kind~ of~ Blue~) AND artist:(Miles~ Davis~)") != std::string::npos);
    // (c) enregistrement du premier titre, puis la liste des pistes de la sortie
    FakeHttp byRecording;
    byRecording.ok("/recording/?query=recording:\"So What\" AND artist:\"Miles Davis\"", fixture("recording_so_what.json"));
    byRecording.ok("/release/rel-kob-0001?inc=recordings", fixture("release_tracks_kind_of_blue.json"));
    byRecording.ok("/release/rel-comp-0099?inc=recordings", fixture("release_tracks_compilation.json"));
    const SearchResult c = findCover(byRecording, settingsFor(), kindOfBlue());
    CHECK(c.status == SearchStatus::Found);
    CHECK(!c.target.releaseGroup && c.target.mbid == "rel-kob-0001");
    CHECK(c.requests == 6);                                                // 4 + enregistrements + 1 sortie
    // Aucune sortie ne contient assez de titres : fin de la recherche, 7 requêtes au plus
    FakeHttp nothing;
    nothing.ok("/recording/?query=", fixture("recording_so_what.json"));
    nothing.ok("/release/rel-kob-0001?inc=recordings", fixture("release_tracks_kind_of_blue.json"));
    nothing.ok("/release/rel-comp-0099?inc=recordings", fixture("release_tracks_compilation.json"));
    AlbumQuery other = kindOfBlue();
    other.titles = {"So What", "Autre 1", "Autre 2", "Autre 3", "Autre 4"};   // 1 titre sur 5 en commun
    const SearchResult n = findCover(nothing, settingsFor(), other);
    CHECK(n.status == SearchStatus::NotFound);
    CHECK(n.requests == kMaxSearchRequests);                               // 1+1+1+1+1+2
    CHECK(nothing.count() == static_cast<size_t>(kMaxSearchRequests));
    // 60 % des titres suffisent quand l'album en a moins de 5
    FakeHttp sixty;
    sixty.ok("/recording/?query=", fixture("recording_so_what.json"));
    sixty.ok("/release/rel-kob-0001?inc=recordings", fixture("release_tracks_kind_of_blue.json"));
    AlbumQuery two = kindOfBlue();
    two.titles = {"So What", "All Blues", "Titre absent"};                  // 2 sur 3 = 67 %
    CHECK(findCover(sixty, settingsFor(), two).status == SearchStatus::Found);
}

void testSearchThresholds() {
    // Un résultat dont le titre ou l'artiste ressemble trop peu n'est pas retenu
    FakeHttp http;
    http.ok("/release-group/?query=", fixture("rg_kind_of_blue.json"));
    AlbumQuery q = kindOfBlue();
    q.artist = "Charles Mingus";                      // aucun résultat n'a cet artiste
    CHECK(findCover(http, settingsFor(), q).status == SearchStatus::NotFound);
    // Un score MusicBrainz inférieur à 85 : refusé, même si titre et artiste concordent
    FakeHttp lowScore;
    lowScore.ok("/release-group/?query=", "{\"release-groups\":[{\"id\":\"rg-low\",\"score\":70,\"title\":\"Kind of Blue\","
                                          "\"primary-type\":\"Album\",\"artist-credit\":[{\"name\":\"Miles Davis\"}]}]}");
    CHECK(findCover(lowScore, settingsFor(), kindOfBlue()).status == SearchStatus::NotFound);
    // Titre trop différent
    FakeHttp title;
    title.ok("/release-group/?query=", "{\"release-groups\":[{\"id\":\"rg-t\",\"score\":100,\"title\":\"Blue Train\","
                                       "\"primary-type\":\"Album\",\"artist-credit\":[{\"name\":\"Miles Davis\"}]}]}");
    CHECK(findCover(title, settingsFor(), kindOfBlue()).status == SearchStatus::NotFound);
}

void testSearchVarious() {
    // « Artistes divers » : requête sur l'album seul, le résultat doit être une compilation
    FakeHttp http;
    http.ok("/release-group/?query=", fixture("rg_various.json"));
    AlbumQuery q;
    q.artist = "Artistes divers";
    q.album = "Now Jazz";
    const SearchResult r = findCover(http, settingsFor(), q);
    CHECK(r.status == SearchStatus::Found && r.target.mbid == "rg-var-0001");
    CHECK(http.calls()[0].url.find("artist:") == std::string::npos);
    // Sans compilation parmi les résultats : introuvable, et pas de recherche élargie
    FakeHttp none;
    none.ok("/release-group/?query=", "{\"release-groups\":[{\"id\":\"rg-x\",\"score\":100,\"title\":\"Now Jazz\","
                                       "\"primary-type\":\"Album\",\"artist-credit\":[{\"name\":\"Some Band\"}]}]}");
    const SearchResult n = findCover(none, settingsFor(), q);
    CHECK(n.status == SearchStatus::NotFound && n.requests == 2);
}

void testSearchFailures() {
    // 503 : délais puis nouvel essai
    FakeHttp http;
    http.on("/release-group/?query=", {{503, ""}, {503, ""}, {200, fixture("rg_kind_of_blue.json")}});
    CHECK(findCover(http, settingsFor(), kindOfBlue()).status == SearchStatus::Found);
    CHECK(http.countContaining("/release-group/?query=") == 3);
    // 503 persistant : abandon après 2, 4 et 8 s (ici abrégés) ; échec passager
    FakeHttp down;
    down.on("/ws/2/", {{503, ""}});
    const SearchResult d = findCover(down, settingsFor(), kindOfBlue());
    CHECK(d.status == SearchStatus::Transient);
    CHECK(down.count() == 4);                                              // 1 + 3 reprises
    // Les délais prévus sont ceux du cahier des charges
    const MusicBrainzSettings defaults;
    CHECK(defaults.backoff.size() == 3 && defaults.backoff[0].count() == 2000 &&
          defaults.backoff[1].count() == 4000 && defaults.backoff[2].count() == 8000);
    // Réseau coupé : échec passager tout de suite
    FakeHttp offline;
    offline.on("/ws/2/", {{0, ""}});
    CHECK(findCover(offline, settingsFor(), kindOfBlue()).status == SearchStatus::Transient);
    CHECK(offline.count() == 1);
    // Réponse illisible : échec passager
    FakeHttp garbled;
    garbled.on("/ws/2/", {{200, "ceci n'est pas du JSON"}});
    CHECK(findCover(garbled, settingsFor(), kindOfBlue()).status == SearchStatus::Transient);
}

// ------------------------------------------------------------------ service
struct Results {
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<CoverResult> items;

    void add(CoverResult r) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            items.push_back(std::move(r));
        }
        wake.notify_all();
    }
    bool waitFor(size_t count, int ms = 20000) {
        std::unique_lock<std::mutex> lock(mutex);
        return wake.wait_for(lock, std::chrono::milliseconds(ms), [&] { return items.size() >= count; });
    }
    CoverResult at(size_t i) {
        std::lock_guard<std::mutex> lock(mutex);
        return items.at(i);
    }
    size_t size() {
        std::lock_guard<std::mutex> lock(mutex);
        return items.size();
    }
};

struct Rig {
    fs::path dir;
    std::unique_ptr<Store> store;
    FakeHttp* http{nullptr};
    std::unique_ptr<CoverService> service;
    Results results;
    std::atomic<int64_t> now{1800000000};

    explicit Rig(const char* name, const std::string& contact = "moi@exemple.org") : dir(tempDir(name)) {
        std::string error;
        store = Store::open(dir / "usb.db", error);
        CHECK(store != nullptr);
        auto fake = std::make_unique<FakeHttp>();
        http = fake.get();
        fake->ok("/release-group/?query=releasegroup:\"Kind of Blue\" AND", fixture("rg_kind_of_blue.json"));
        fake->ok("/release-group/rg-kob-0002/front-500", makeImage(500, 500, false));
        CoverServiceOptions options;
        options.cacheDir = dir / "cache";
        options.contact = contact;
        options.version = "9.9";
        options.musicBrainzServer = "http://fake";
        options.coverArtServer = "http://fake-caa";
        options.backoff = {std::chrono::milliseconds(1), std::chrono::milliseconds(1), std::chrono::milliseconds(1)};
        options.clock = [this] { return now.load(); };
        fs::create_directories(options.cacheDir);
        cacheDir = options.cacheDir;
        service = std::make_unique<CoverService>(store.get(), std::move(fake), std::move(options),
                                                 [this](CoverResult r) { results.add(std::move(r)); });
    }
    ~Rig() {
        service.reset();
        store.reset();
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
    fs::path cacheDir;
};

CoverAlbum kobAlbum(const std::string& id = "album-1") {
    CoverAlbum a;
    a.id = id;
    a.artist = "Miles Davis";
    a.album = "Kind of Blue";
    a.year = 1959;
    a.trackCount = 5;
    a.titles = kindOfBlue().titles;
    return a;
}

void testServiceFlow() {
    Rig rig("flow");
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    CoverResult r = rig.results.at(0);
    CHECK(r.albumId == "album-1" && r.outcome == CoverOutcome::Found && !r.fromCache);
    CHECK(!r.image.empty() && r.image.compare(1, 3, "PNG") == 0);
    // Enregistrée dans le cache, et inscrite dans l'index commun (EF-COV-06)
    CHECK(fs::exists(rig.cacheDir / "cover_rg-rg-kob-0002.png"));
    cdp::CoverIndex index(rig.cacheDir / "cover_index.json");
    CHECK(index.lookup(cdp::coverKey("Miles Davis", "Kind of Blue")) == "cover_rg-rg-kob-0002");
    const size_t calls = rig.http->count();
    CHECK(calls == 2);                                                     // une recherche, une image
    CHECK(rig.http->calls()[1].url == "http://fake-caa/release-group/rg-kob-0002/front-500");
    CHECK(rig.http->calls()[1].userAgent == "CDPlat-in3D/9.9 ( moi@exemple.org )");
    // Deuxième affichage : cache, sans aucune requête
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(2));
    r = rig.results.at(1);
    CHECK(r.outcome == CoverOutcome::Found && r.fromCache);
    CHECK(rig.http->count() == calls);
}

void testServiceThumbnailFallback() {
    // Miniature absente (404) : l'image entière est demandée (EF-COV-04)
    Rig rig("fallback");
    rig.http->on("/release-group/rg-kob-0002/front-500", {{404, ""}});
    rig.http->ok("$/rg-kob-0002/front", makeImage(400, 400, true));
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    const CoverResult r = rig.results.at(0);
    CHECK(r.outcome == CoverOutcome::Found);
    CHECK(static_cast<unsigned char>(r.image[0]) == 0xFF);                 // un JPEG
    CHECK(rig.http->countContaining("front-500") == 1);
    CHECK(rig.http->countContaining("/rg-kob-0002/front") == 2);
}

void testServiceBigImageReduced() {
    // Image entière trop grande : réduite à 512 avant d'être enregistrée
    Rig rig("big");
    rig.http->on("/release-group/rg-kob-0002/front-500", {{404, ""}});
    rig.http->ok("$/rg-kob-0002/front", makeImage(1500, 1500, false));
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    int w = 0, h = 0;
    CHECK(dimensions(rig.results.at(0).image, w, h) && w == 512 && h == 512);
}

void testServiceNegativeCache() {
    Rig rig("negative");
    rig.http->on("/release-group/rg-kob-0002/", {{404, ""}});              // pas d'image de face
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    CHECK(rig.results.at(0).outcome == CoverOutcome::None);
    const std::string key = cdp::coverKey("Miles Davis", "Kind of Blue");
    CHECK(rig.store->coverMissActive(key, rig.now.load()));               // cache négatif de 30 jours
    const size_t calls = rig.http->count();
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(2));
    CHECK(rig.results.at(1).outcome == CoverOutcome::None);
    CHECK(rig.http->count() == calls);                                     // aucune requête
    // 31 jours plus tard : la recherche reprend
    rig.now += 31LL * 24 * 3600;
    CHECK(!rig.store->coverMissActive(key, rig.now.load()));
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(3));
    CHECK(rig.http->count() > calls);
}

void testServiceOffline() {
    // Réseau coupé : pas de message, pas de cache négatif ; retenté à la demande suivante
    Rig rig("offline");
    rig.http->on("/ws/2/", {{0, ""}, {200, fixture("rg_kind_of_blue.json")}});
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    CHECK(rig.results.at(0).outcome == CoverOutcome::Offline);
    CHECK(!rig.store->coverMissActive(cdp::coverKey("Miles Davis", "Kind of Blue"), rig.now.load()));
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(2));
    CHECK(rig.results.at(1).outcome == CoverOutcome::Found);               // le réseau est revenu
    // 503 persistant : jamais de cache négatif non plus
    Rig busy("busy");
    busy.http->on("/ws/2/", {{503, ""}});
    busy.service->request(kobAlbum(), 0);
    CHECK(busy.results.waitFor(1));
    CHECK(busy.results.at(0).outcome == CoverOutcome::Offline);
    CHECK(!busy.store->coverMissActive(cdp::coverKey("Miles Davis", "Kind of Blue"), busy.now.load()));
    // Image qui échoue par le réseau après une recherche réussie : idem
    Rig image("image");
    image.http->on("/release-group/rg-kob-0002/", {{0, ""}});
    image.service->request(kobAlbum(), 0);
    CHECK(image.results.waitFor(1));
    CHECK(image.results.at(0).outcome == CoverOutcome::Offline);
    CHECK(!image.store->coverMissActive(cdp::coverKey("Miles Davis", "Kind of Blue"), image.now.load()));
}

void testServiceContact() {
    // Sans adresse de contact valide : aucune requête, signalé une seule fois (EF-COV-10)
    for (const char* contact : {"", "pas une adresse"}) {
        Rig rig("contact", contact);
        rig.service->request(kobAlbum("a"), 0);
        CHECK(rig.results.waitFor(1));
        CoverResult r = rig.results.at(0);
        CHECK(r.outcome == CoverOutcome::None && r.contactRequired);
        CoverAlbum other = kobAlbum("b");
        other.album = "Autre album";
        rig.service->request(other, 0);
        CHECK(rig.results.waitFor(2));
        CHECK(!rig.results.at(1).contactRequired);
        CHECK(rig.http->count() == 0);
    }
}

void testServiceUnknownArtist() {
    Rig rig("unknown");
    CoverAlbum a = kobAlbum();
    a.artist = "Artiste inconnu";
    rig.service->request(a, 0);
    CHECK(rig.results.waitFor(1));
    CHECK(rig.results.at(0).outcome == CoverOutcome::None && !rig.results.at(0).contactRequired);
    CHECK(rig.http->count() == 0);                                         // aucune requête en ligne
}

void testServiceCommonCache() {
    // Pochette déjà enregistrée par le lecteur de CD : aucune requête
    Rig rig("cdcache");
    const std::string png = makeImage(300, 300, false);
    CHECK(!cdpui::CoverArtService::saveCover(rig.cacheDir / "cover_rel-cd-1", png).empty());
    CHECK(cdp::CoverIndex(rig.cacheDir / "cover_index.json").record(cdp::coverKey("Miles Davis", "Kind of Blue"), "cover_rel-cd-1"));
    rig.service->request(kobAlbum(), 0);
    CHECK(rig.results.waitFor(1));
    const CoverResult r = rig.results.at(0);
    CHECK(r.outcome == CoverOutcome::Found && r.fromCache && r.image == png);
    CHECK(rig.http->count() == 0);
    // Même album, autre écriture : même clé
    CoverAlbum spelled = kobAlbum("b");
    spelled.artist = "MILES  DAVIS";
    spelled.album = "kind of blue";
    rig.service->request(spelled, 0);
    CHECK(rig.results.waitFor(2));
    CHECK(rig.results.at(1).fromCache && rig.http->count() == 0);
}

void testServicePriorities() {
    // Le premier album occupe le fil ; les autres attendent : l'album en cours passe devant et
    // seuls les 4 voisins les plus récents sont gardés (EF-COV-08)
    Rig rig("priority");
    std::mutex gateMutex;
    std::condition_variable gateWake;
    bool open = false;
    rig.http->holdFirst([&] {
        std::unique_lock<std::mutex> lock(gateMutex);
        gateWake.wait(lock, [&] { return open; });
    });
    const auto album = [](const char* id) {
        CoverAlbum a;
        a.id = id;
        a.artist = "Artiste";
        a.album = std::string("Album ") + id;
        return a;
    };
    rig.service->request(album("A"), 1);
    // Le fil prend A avant que les autres n'arrivent
    for (int i = 0; i < 400 && rig.http->count() == 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    CHECK(rig.http->count() == 1);
    for (const char* id : {"B", "C", "D", "E", "F"}) {
        rig.service->request(album(id), 1);
    }
    rig.service->request(album("D"), 1);          // déjà en attente : une seule fois
    rig.service->request(album("CUR1"), 0);
    rig.service->request(album("CUR2"), 0);       // remplace CUR1 : une seule demande en cours
    {
        std::lock_guard<std::mutex> lock(gateMutex);
        open = true;
    }
    gateWake.notify_all();
    CHECK(rig.results.waitFor(6));
    std::this_thread::sleep_for(std::chrono::milliseconds(300));           // rien d'autre ne doit venir
    std::vector<std::string> order;
    for (size_t i = 0; i < rig.results.size(); ++i) {
        order.push_back(rig.results.at(i).albumId);
    }
    CHECK(order.size() == 6);
    // L'album en cours juste après A ; puis les voisins gardés (4 au plus)
    CHECK(order.size() >= 2 && order[0] == "A" && order[1] == "CUR2");
    CHECK(std::count(order.begin(), order.end(), "B") == 0);               // le plus ancien est écarté
    CHECK(std::count(order.begin(), order.end(), "CUR1") == 0);
    for (const char* id : {"C", "D", "E", "F"}) {
        CHECK(std::count(order.begin(), order.end(), id) == 1);
    }
}

void testServiceRateLimit() {
    // Au plus une requête par seconde vers MusicBrainz, lecteur de CD compris (EF-COV-05)
    cdp::RequestGate::instance().setIntervalForTesting(cdp::RequestGate::kInterval);
    Rig rig("rate");
    std::vector<Clock::time_point> cdRequests;
    std::mutex cdMutex;
    std::thread cd([&] {
        // Le lecteur de CD interroge MusicBrainz en même temps
        for (int i = 0; i < 2; ++i) {
            CHECK(cdp::RequestGate::instance().acquire());
            std::lock_guard<std::mutex> lock(cdMutex);
            cdRequests.push_back(Clock::now());
        }
    });
    CoverAlbum other = kobAlbum("b");
    other.album = "Autre album";
    rig.http->ok("/release-group/?query=releasegroup:\"Autre album\" AND",
                 "{\"release-groups\":[{\"id\":\"rg-b-0001\",\"score\":100,\"title\":\"Autre album\","
                 "\"primary-type\":\"Album\",\"artist-credit\":[{\"name\":\"Miles Davis\"}]}]}");
    rig.service->request(kobAlbum("a"), 0);
    rig.service->request(other, 1);
    CHECK(rig.results.waitFor(2, 60000));
    cd.join();
    std::vector<Clock::time_point> all;
    for (const FakeHttp::Call& call : rig.http->calls()) {
        if (call.url.find("/ws/2/") != std::string::npos) {
            all.push_back(call.at);
        }
    }
    all.insert(all.end(), cdRequests.begin(), cdRequests.end());
    CHECK(all.size() == 4);                                                 // 2 du service, 2 du lecteur de CD
    std::sort(all.begin(), all.end());
    for (size_t i = 1; i < all.size(); ++i) {
        const auto gap = std::chrono::duration_cast<std::chrono::milliseconds>(all[i] - all[i - 1]);
        CHECK(gap.count() >= 1000);
    }
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
}

void testStoreMiss() {
    const fs::path dir = tempDir("store");
    std::string error;
    auto store = Store::open(dir / "usb.db", error);
    CHECK(store != nullptr);
    CHECK(!store->coverMissActive("k", 100));
    CHECK(store->setCoverMiss("k", 200));
    CHECK(store->coverMissActive("k", 100));
    CHECK(!store->coverMissActive("k", 200));                              // échue
    CHECK(store->clearCoverMiss("k"));
    CHECK(!store->coverMissActive("k", 100));
    store.reset();
    auto again = Store::open(dir / "usb.db", error);                       // survit à la réouverture
    CHECK(again && !again->coverMissActive("k", 100));
    again->setCoverMiss("k", 5000);
    again.reset();
    CHECK(Store::open(dir / "usb.db", error)->coverMissActive("k", 100));
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

} // namespace

int main() {
    cdp::RequestGate::instance().setIntervalForTesting(std::chrono::milliseconds(1));
    testHelpers();
    testReduce();
    testSearchBasics();
    testSearchEditionAndEscape();
    testSearchRelease();
    testSearchWidened();
    testSearchThresholds();
    testSearchVarious();
    testSearchFailures();
    testServiceFlow();
    testServiceThumbnailFallback();
    testServiceBigImageReduced();
    testServiceNegativeCache();
    testServiceOffline();
    testServiceContact();
    testServiceUnknownArtist();
    testServiceCommonCache();
    testServicePriorities();
    testServiceRateLimit();
    testStoreMiss();
    return TEST_RESULT();
}
