#include "mb_search.h"

#include "plugins/common/online/request_gate.h"
#include "usb/library/metadata.h"
#include "usb/library/text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>
#include <thread>

namespace cdpusb {

using json = nlohmann::json;

namespace {

constexpr double kMinSimilarity = 0.85;       // EF-COV-03
constexpr int kMinScore = 85;                 // score MusicBrainz minimal
constexpr size_t kMaxCompared = 160;          // longueur comparée : borne le coût du calcul

std::string lowerAscii(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

bool sleepUnlessCancelled(std::chrono::milliseconds delay, const std::atomic<bool>* cancel) {
    const auto end = std::chrono::steady_clock::now() + delay;
    while (std::chrono::steady_clock::now() < end) {
        if (cancel && cancel->load()) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return !(cancel && cancel->load());
}

std::string stringOf(const json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : std::string();
}

int intOf(const json& object, const char* key) {
    const auto it = object.find(key);
    if (it != object.end() && it->is_number()) {
        return static_cast<int>(it->get<double>());
    }
    if (it != object.end() && it->is_string()) {
        return std::atoi(it->get<std::string>().c_str());
    }
    return 0;
}

// Transport vers MusicBrainz : file commune, User-Agent, 503 avec délai exponentiel, plafond
class Api {
public:
    enum class Reply { Ok, Transient, Budget };

    Api(IHttpClient& http, const MusicBrainzSettings& settings) : http_(http), settings_(settings) {}

    // `path` commence par « /ws/2/ » ; la réponse est du JSON
    Reply get(const std::string& path, json& out) {
        if (requests_ >= kMaxSearchRequests) {
            return Reply::Budget;
        }
        ++requests_;
        HttpRequest request;
        request.url = settings_.server + path;
        request.userAgent = settings_.userAgent;
        request.accept = "application/json";
        request.maxBytes = 4u * 1024 * 1024;
        for (size_t attempt = 0;; ++attempt) {
            if (!cdp::RequestGate::instance().acquire(settings_.cancel)) {
                return Reply::Transient;                 // annulé
            }
            const HttpResponse response = http_.get(request, settings_.cancel);
            if (response.status == 200) {
                out = json::parse(response.body, nullptr, false);
                return out.is_object() ? Reply::Ok : Reply::Transient;
            }
            // 503 (et 429) : délai exponentiel puis abandon ; le reste est un échec passager
            if ((response.status == 503 || response.status == 429) && attempt < settings_.backoff.size()) {
                if (!sleepUnlessCancelled(settings_.backoff[attempt], settings_.cancel)) {
                    return Reply::Transient;
                }
                continue;
            }
            return Reply::Transient;
        }
    }

    int requests() const { return requests_; }

private:
    IHttpClient& http_;
    const MusicBrainzSettings& settings_;
    int requests_{0};
};

struct Credit {
    std::string joined;                  // « Miles Davis », « A feat. B »
    std::vector<std::string> names;      // chaque artiste du crédit
};

Credit creditOf(const json& item) {
    Credit credit;
    const auto it = item.find("artist-credit");
    if (it == item.end() || !it->is_array()) {
        return credit;
    }
    for (const json& part : *it) {
        if (!part.is_object()) {
            continue;
        }
        std::string name = stringOf(part, "name");
        credit.joined += name + stringOf(part, "joinphrase");
        if (!name.empty()) {
            credit.names.push_back(name);
        }
        const auto artist = part.find("artist");
        if (artist != part.end() && artist->is_object()) {
            const std::string real = stringOf(*artist, "name");
            if (!real.empty() && real != name) {
                credit.names.push_back(real);
            }
        }
    }
    return credit;
}

double artistSimilarity(const Credit& credit, const std::string& wanted) {
    double best = similarity(credit.joined, wanted);
    for (const std::string& name : credit.names) {
        best = std::max(best, similarity(name, wanted));
    }
    return best;
}

int yearOf(const std::string& date) {
    return date.size() >= 4 ? std::atoi(date.substr(0, 4).c_str()) : 0;
}

bool isCompilation(const json& item) {
    const auto it = item.find("secondary-types");
    if (it == item.end() || !it->is_array()) {
        return false;
    }
    for (const json& type : *it) {
        if (type.is_string() && lowerAscii(type.get<std::string>()) == "compilation") {
            return true;
        }
    }
    return false;
}

struct Candidate {
    std::string id;
    double rank{0};
    std::string title;
    int year{0};
};

// Meilleur résultat d'une liste de groupes de sorties ou de sorties (EF-COV-03)
bool choose(const json& list, const AlbumQuery& query, bool various, bool releases, Candidate& best) {
    bool found = false;
    if (!list.is_array()) {
        return false;
    }
    for (const json& item : list) {
        if (!item.is_object()) {
            continue;
        }
        const std::string id = stringOf(item, "id");
        if (id.empty() || intOf(item, "score") < kMinScore) {
            continue;
        }
        const double titleSimilarity = similarity(stringOf(item, "title"), query.album);
        if (titleSimilarity < kMinSimilarity) {
            continue;
        }
        const Credit credit = creditOf(item);
        double artistScore = 1.0;
        if (various) {
            // Une compilation : l'artiste est « Various Artists » et le type secondaire le dit
            const bool variousCredit = credit.names.empty() ? false : artistSimilarity(credit, "Various Artists") >= kMinSimilarity;
            if (!variousCredit || (!releases && !isCompilation(item))) {
                continue;
            }
        } else {
            artistScore = artistSimilarity(credit, query.artist);
            if (artistScore < kMinSimilarity) {
                continue;
            }
        }
        // Départage : type primaire Album, puis année identique (sorties : nombre de pistes)
        double rank = titleSimilarity + artistScore;
        if (!releases) {
            if (lowerAscii(stringOf(item, "primary-type")) == "album") {
                rank += 0.02;
            }
            if (query.year > 0 && yearOf(stringOf(item, "first-release-date")) == query.year) {
                rank += 0.01;
            }
        } else if (query.trackCount > 0 && intOf(item, "track-count") == query.trackCount) {
            rank += 0.02;
        }
        if (!found || rank > best.rank) {
            best = {id, rank, stringOf(item, "title"),
                    yearOf(stringOf(item, releases ? "date" : "first-release-date"))};
            found = true;
        }
    }
    return found;
}

std::string quotedTerm(const std::string& text) { return "\"" + luceneEscape(text) + "\""; }

std::string search(const char* entity, const std::string& query) {
    return std::string("/ws/2/") + entity + "/?query=" + urlEncode(query) + "&fmt=json&limit=10";
}

// Chaque mot suivi de « ~ » : recherche floue, sans guillemets (EF-COV-09 a)
std::string fuzzy(const std::string& text) {
    std::string out;
    std::string word;
    const auto flush = [&] {
        if (!word.empty()) {
            out += (out.empty() ? "" : " ") + word + "~";
            word.clear();
        }
    };
    for (const unsigned char c : luceneEscape(text)) {
        if (std::isspace(c)) {
            flush();
        } else {
            word.push_back(static_cast<char>(c));
        }
    }
    flush();
    return out;
}

// EF-COV-09 (c) : une recherche d'enregistrements, puis la liste des pistes d'au plus deux sorties
bool searchByRecording(Api& api, const AlbumQuery& query, CoverTarget& target, Api::Reply& failure) {
    if (query.titles.empty()) {
        return false;
    }
    json reply;
    failure = api.get(search("recording", "recording:" + quotedTerm(query.titles.front()) + " AND artist:" +
                                              quotedTerm(query.artist)),
                      reply);
    if (failure != Api::Reply::Ok) {
        return false;
    }
    // Sorties candidates, par nombre d'apparitions puis par ressemblance du titre de l'album
    struct Release {
        std::string id;
        std::string rgId;
        int seen{0};
        double titleSimilarity{0};
    };
    std::vector<Release> releases;
    const auto recordings = reply.find("recordings");
    if (recordings == reply.end() || !recordings->is_array()) {
        return false;
    }
    for (const json& recording : *recordings) {
        const auto list = recording.find("releases");
        if (!recording.is_object() || list == recording.end() || !list->is_array()) {
            continue;
        }
        for (const json& release : *list) {
            const std::string id = stringOf(release, "id");
            if (id.empty()) {
                continue;
            }
            auto it = std::find_if(releases.begin(), releases.end(), [&](const Release& r) { return r.id == id; });
            if (it == releases.end()) {
                Release r;
                r.id = id;
                r.titleSimilarity = similarity(stringOf(release, "title"), query.album);
                const auto group = release.find("release-group");
                if (group != release.end() && group->is_object()) {
                    r.rgId = stringOf(*group, "id");
                }
                releases.push_back(r);
                it = releases.end() - 1;
            }
            ++it->seen;
        }
    }
    std::stable_sort(releases.begin(), releases.end(), [](const Release& a, const Release& b) {
        return a.titleSimilarity != b.titleSimilarity ? a.titleSimilarity > b.titleSimilarity : a.seen > b.seen;
    });
    for (size_t i = 0; i < releases.size() && i < 2; ++i) {
        json tracks;
        failure = api.get("/ws/2/release/" + releases[i].id + "?inc=recordings&fmt=json", tracks);
        if (failure == Api::Reply::Budget) {
            return false;
        }
        if (failure != Api::Reply::Ok) {
            return false;
        }
        std::vector<std::string> remote;
        const auto media = tracks.find("media");
        if (media != tracks.end() && media->is_array()) {
            for (const json& medium : *media) {
                const auto list = medium.find("tracks");
                if (!medium.is_object() || list == medium.end() || !list->is_array()) {
                    continue;
                }
                for (const json& track : *list) {
                    remote.push_back(stringOf(track, "title"));
                }
            }
        }
        size_t common = 0;
        for (const std::string& title : query.titles) {
            const bool present = std::any_of(remote.begin(), remote.end(), [&](const std::string& r) {
                return similarity(r, title) >= kMinSimilarity;
            });
            common += present ? 1 : 0;
        }
        // Au moins 3 titres, ou 60 % de ceux de l'album local
        if (common >= 3 || (!query.titles.empty() && common * 10 >= query.titles.size() * 6)) {
            target.releaseGroup = false;
            target.mbid = releases[i].id;
            failure = Api::Reply::Ok;
            return true;
        }
        failure = Api::Reply::Ok;
    }
    return false;
}

} // namespace

std::string luceneEscape(const std::string& text) {
    // + - && || ! ( ) { } [ ] ^ " ~ * ? : \ /
    static const std::string special = "+-!(){}[]^\"~*?:\\/";
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if ((c == '&' || c == '|') && i + 1 < text.size() && text[i + 1] == c) {
            out += '\\';
            out += c;
            out += '\\';
            out += c;
            ++i;
            continue;
        }
        if (special.find(c) != std::string::npos) {
            out += '\\';
        }
        out += c;
    }
    return out;
}

std::string urlEncode(const std::string& text) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (const unsigned char c : text) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string stripEditionSuffix(const std::string& album) {
    static const char* const kWords[] = {"remaster", "deluxe", "edition", "disc", "cd", "bonus", "expanded",
                                         "anniversary", "reissue", "version", "special", "legacy"};
    std::string out = trim(album);
    for (;;) {
        // Un groupe final entre parenthèses ou crochets dont le texte nomme une édition
        if (out.empty() || (out.back() != ')' && out.back() != ']')) {
            break;
        }
        const char open = out.back() == ')' ? '(' : '[';
        const size_t at = out.rfind(open);
        if (at == std::string::npos || at == 0) {
            break;
        }
        const std::string inside = lowerAscii(out.substr(at + 1, out.size() - at - 2));
        const bool edition = std::any_of(std::begin(kWords), std::end(kWords), [&](const char* word) {
            return inside.find(word) != std::string::npos;
        });
        if (!edition) {
            break;
        }
        out = trim(out.substr(0, at));
    }
    return out.empty() ? trim(album) : out;
}

double similarity(const std::string& a, const std::string& b) {
    std::string x = foldKey(a);
    std::string y = foldKey(b);
    if (x.size() > kMaxCompared) {
        x.resize(kMaxCompared);
    }
    if (y.size() > kMaxCompared) {
        y.resize(kMaxCompared);
    }
    const size_t longest = std::max(x.size(), y.size());
    if (longest == 0) {
        return 1.0;
    }
    std::vector<size_t> previous(y.size() + 1), current(y.size() + 1);
    for (size_t j = 0; j <= y.size(); ++j) {
        previous[j] = j;
    }
    for (size_t i = 1; i <= x.size(); ++i) {
        current[0] = i;
        for (size_t j = 1; j <= y.size(); ++j) {
            const size_t substitution = previous[j - 1] + (x[i - 1] == y[j - 1] ? 0 : 1);
            current[j] = std::min({previous[j] + 1, current[j - 1] + 1, substitution});
        }
        std::swap(previous, current);
    }
    return 1.0 - static_cast<double>(previous[y.size()]) / static_cast<double>(longest);
}

bool isVariousArtists(const std::string& artist) {
    const std::string key = foldKey(artist);
    return key == foldKey(kVariousArtists) || key == "various artists" || key == "various" || key == "va";
}

bool isUnknownArtist(const std::string& artist) {
    const std::string key = foldKey(artist);
    return key.empty() || key == foldKey(kUnknownArtist) || key == "unknown artist" || key == "unknown";
}

std::string makeUserAgent(const std::string& version, const std::string& contact) {
    return "CDPlat-in3D/" + version + " ( " + contact + " )";
}

bool validContact(const std::string& contact) {
    if (contact.empty() || contact.size() > 254) {
        return false;
    }
    for (const unsigned char c : contact) {
        if (c <= 0x20 || c == 0x7F) {
            return false;                    // espace ou caractère de contrôle
        }
    }
    const size_t at = contact.find('@');
    if (at == std::string::npos || at == 0 || at != contact.rfind('@') || at + 1 >= contact.size()) {
        return false;
    }
    const std::string domain = contact.substr(at + 1);
    const size_t dot = domain.find('.');
    return dot != std::string::npos && dot > 0 && domain.back() != '.' && domain.front() != '.';
}

SearchResult findCover(IHttpClient& http, const MusicBrainzSettings& settings, const AlbumQuery& original) {
    SearchResult result;
    AlbumQuery query = original;
    query.album = stripEditionSuffix(query.album);
    const bool various = isVariousArtists(query.artist);
    Api api(http, settings);

    const auto finish = [&](SearchStatus status) {
        result.status = status;
        result.requests = api.requests();
        return result;
    };
    Candidate best;
    const auto found = [&](bool releaseGroup, const std::string& id) {
        result.target.releaseGroup = releaseGroup;
        result.target.mbid = id;
        if (best.id == id) {
            result.title = best.title;
            result.year = best.year;
        }
        return finish(SearchStatus::Found);
    };
    // Une requête de recherche : Ok, ou la fin de la recherche (échec passager, plafond)
    json reply;
    const auto query1 = [&](const std::string& path, const char* list, bool releases, bool filterArtist,
                            Api::Reply& state) {
        state = api.get(path, reply);
        if (state != Api::Reply::Ok) {
            return false;
        }
        const auto items = reply.find(list);
        if (items == reply.end()) {
            return false;
        }
        AlbumQuery scoped = query;
        (void)filterArtist;
        return choose(*items, scoped, various, releases, best);
    };
    Api::Reply state = Api::Reply::Ok;
    const auto ended = [&]() { return state == Api::Reply::Transient; };

    // 1. Groupe de sorties : album et artiste entre guillemets (« Artistes divers » : album seul)
    const std::string artistClause = various ? std::string() : " AND artist:" + quotedTerm(query.artist);
    if (query1(search("release-group", "releasegroup:" + quotedTerm(query.album) + artistClause), "release-groups", false,
               true, state)) {
        return found(true, best.id);
    }
    if (ended()) {
        return finish(SearchStatus::Transient);
    }
    // 2. Sortie, avec bonus si le nombre de pistes correspond
    if (query1(search("release", "release:" + quotedTerm(query.album) + artistClause), "releases", true, true,
               state)) {
        return found(false, best.id);
    }
    if (ended()) {
        return finish(SearchStatus::Transient);
    }
    if (various) {
        return finish(SearchStatus::NotFound);       // pas de recherche élargie sur les compilations
    }
    // 3. (a) sans guillemets, en recherche floue
    if (query1(search("release-group", "releasegroup:(" + fuzzy(query.album) + ") AND artist:(" +
                                           fuzzy(query.artist) + ")"),
               "release-groups", false, true, state)) {
        return found(true, best.id);
    }
    if (ended()) {
        return finish(SearchStatus::Transient);
    }
    // 4. (b) album seul, l'artiste étant filtré localement
    if (query1(search("release-group", "releasegroup:" + quotedTerm(query.album)), "release-groups", false, true,
               state)) {
        return found(true, best.id);
    }
    if (ended()) {
        return finish(SearchStatus::Transient);
    }
    // 5. (c) enregistrement du premier titre, puis les pistes d'au plus deux sorties
    CoverTarget target;
    Api::Reply failure = Api::Reply::Ok;
    if (searchByRecording(api, query, target, failure)) {
        return found(target.releaseGroup, target.mbid);
    }
    if (failure == Api::Reply::Transient) {
        return finish(SearchStatus::Transient);
    }
    return finish(SearchStatus::NotFound);
}

} // namespace cdpusb
