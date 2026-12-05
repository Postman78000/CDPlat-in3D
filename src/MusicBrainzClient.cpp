#include "MusicBrainzClient.hpp"
#include "../core/platform.h"
#include "../core/platform_paths.h"
#include "Debug.hpp"
#include "runtime_log.h"
#include "../plugins/common/online/request_gate.h"

#include "../core/curl_certificates.h"
#include <curl/curl.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <thread>

#if CDP_HAS_LIBDISCID
  #include <discid/discid.h>
#endif

#if CDP_OS_WINDOWS
  #include <windows.h>
  #include <bcrypt.h>
#else
  #include <openssl/sha.h>
#endif

using json = nlohmann::json;

namespace {

constexpr size_t kSha1Length = 20;
constexpr int kMaxTracks = 99;
// musicbrainz.org met parfois plus de 20 s à répondre
constexpr long kRequestTimeoutSeconds = 45;
// Les refus passagers (503) sont courants et vite surmontés : l'échec n'est
// signalé à l'écran que s'il dure
constexpr auto kSilentRetryPeriod = std::chrono::seconds(30);
// Sans donnée personnelle ; surchargeable (MusicBrainz apprécie un contact)
constexpr const char* kDefaultUserAgent = "CDPlayer-CDPlat-in3D/2.0";

bool sha1(const std::string& data, unsigned char (&digest)[kSha1Length]) {
#if CDP_OS_WINDOWS
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) != 0) {
        return false;
    }
    const NTSTATUS status = BCryptHash(
        algorithm, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
        static_cast<ULONG>(data.size()), digest, static_cast<ULONG>(kSha1Length));
    BCryptCloseAlgorithmProvider(algorithm, 0);
    return status == 0;
#else
    SHA1(reinterpret_cast<const unsigned char*>(data.data()), data.size(), digest);
    return true;
#endif
}

std::string hexField(int value, int width) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%0*X", width, static_cast<unsigned int>(value));
    return buffer;
}

bool isValidToc(const MusicBrainzToc& toc) {
    return toc.firstTrack >= 1 && toc.lastTrack >= toc.firstTrack && toc.lastTrack <= kMaxTracks &&
           toc.offsets.size() == static_cast<size_t>(toc.lastTrack - toc.firstTrack + 1);
}

std::filesystem::path cachePath(const std::string& discId) {
    return cdp::cacheFile("musicbrainz_" + discId + ".json");
}

std::string stringValue(const json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_string()) {
            return it->get<std::string>();
        }
    }
    return std::string();
}

const json* arrayValue(const json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_array()) {
            return &*it;
        }
    }
    return nullptr;
}

// Support contenant le disque demandé, sinon le premier
const json* selectMedium(const json& media, const std::string& discId) {
    for (const json& medium : media) {
        if (const json* discs = arrayValue(medium, "discs")) {
            for (const json& disc : *discs) {
                if (stringValue(disc, "id") == discId) {
                    return &medium;
                }
            }
        }
    }
    return media.empty() ? nullptr : &media.front();
}

size_t appendToString(char* data, size_t size, size_t count, void* user) {
    constexpr size_t kMaxBody = 8 * 1024 * 1024;
    std::string* body = static_cast<std::string*>(user);
    if (body->size() + size * count > kMaxBody) {
        return 0;
    }
    body->append(data, size * count);
    return size * count;
}

int abortIfCancelled(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto* cancel = static_cast<const std::atomic<bool>*>(user);
    return (cancel && cancel->load()) ? 1 : 0;
}

bool isCancelled(const std::atomic<bool>* cancel) {
    return cancel && cancel->load();
}

// MusicBrainz impose au plus une requête par seconde
// (file commune avec le lecteur USB, EF-COV-05)
bool waitForRequestSlot(const std::atomic<bool>* cancel) {
    return cdp::RequestGate::instance().acquire(cancel);
}

bool waitUnlessCancelled(std::chrono::milliseconds delay, const std::atomic<bool>* cancel) {
    const auto end = std::chrono::steady_clock::now() + delay;
    while (std::chrono::steady_clock::now() < end) {
        if (isCancelled(cancel)) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return !isCancelled(cancel);
}

// Statut HTTP reçu, ou 0 sans réponse exploitable
long httpGet(const std::string& url, std::string& body, const std::atomic<bool>* cancel) {
    static std::once_flag curlInit;
    std::call_once(curlInit, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

    CURL* curl = curl_easy_init();
    if (!curl) {
        return 0;
    }

    const char* agentOverride = std::getenv("CDPLAT_IN3D_USER_AGENT");
    const char* agent = (agentOverride && agentOverride[0] != '\0') ? agentOverride : kDefaultUserAgent;

    curl_slist* headers = curl_slist_append(nullptr, "Accept: application/json");
    cdp::useSystemCertificates(curl);
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, agent);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendToString);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, kRequestTimeoutSeconds);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortIfCancelled);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, const_cast<std::atomic<bool>*>(cancel));
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);

    char detail[CURL_ERROR_SIZE] = {};
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, detail);

    const CURLcode result = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    char* address = nullptr;
    curl_easy_getinfo(curl, CURLINFO_PRIMARY_IP, &address);
    double lookup = 0, connect = 0, secured = 0, total = 0;
    curl_easy_getinfo(curl, CURLINFO_NAMELOOKUP_TIME, &lookup);
    curl_easy_getinfo(curl, CURLINFO_CONNECT_TIME, &connect);
    curl_easy_getinfo(curl, CURLINFO_APPCONNECT_TIME, &secured);
    curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &total);
    runtime_log::infof("[MusicBrainz] reponse : http=%ld curl=%d (%s) ip=%s "
                       "dns=%.2fs tcp=%.2fs tls=%.2fs total=%.2fs %s",
                       status, static_cast<int>(result), curl_easy_strerror(result),
                       (address && address[0]) ? address : "-", lookup, connect, secured, total,
                       detail);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK) {
        if (!isCancelled(cancel)) {
            ERROR_PRINT("MusicBrainz request failed: %s\n", curl_easy_strerror(result));
        }
        return 0;
    }
    if (status != 200) {
        runtime_log::warningf("MusicBrainz HTTP status %ld", status);
    }
    return status;
}

} // namespace

std::string MusicBrainzClient::base64EncodeMusicBrainz(const unsigned char* data, size_t len) {
    // Base64 MusicBrainz : '.' '_' '-' à la place de '+' '/' '='
    static const char* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789._";
    std::string out;
    out.reserve((len + 2) / 3 * 4);
    for (size_t i = 0; i < len; i += 3) {
        const size_t remaining = len - i;
        const unsigned int block =
            (static_cast<unsigned int>(data[i]) << 16) |
            (remaining > 1 ? static_cast<unsigned int>(data[i + 1]) << 8 : 0u) |
            (remaining > 2 ? static_cast<unsigned int>(data[i + 2]) : 0u);
        out.push_back(alphabet[(block >> 18) & 0x3f]);
        out.push_back(alphabet[(block >> 12) & 0x3f]);
        out.push_back(remaining > 1 ? alphabet[(block >> 6) & 0x3f] : '-');
        out.push_back(remaining > 2 ? alphabet[block & 0x3f] : '-');
    }
    return out;
}

std::string MusicBrainzClient::calculateDiscIdInternal(const MusicBrainzToc& toc) {
    if (!isValidToc(toc)) {
        return std::string();
    }

    // Premier et dernier numéro, puis 100 offsets : lead-out et pistes 1..99
    std::string text = hexField(toc.firstTrack, 2) + hexField(toc.lastTrack, 2) +
                       hexField(toc.leadoutOffset, 8);
    for (int number = 1; number <= kMaxTracks; ++number) {
        const bool present = number >= toc.firstTrack && number <= toc.lastTrack;
        text += hexField(present ? toc.offsets[static_cast<size_t>(number - toc.firstTrack)] : 0, 8);
    }

    unsigned char digest[kSha1Length];
    if (!sha1(text, digest)) {
        return std::string();
    }
    return base64EncodeMusicBrainz(digest, kSha1Length);
}

std::string MusicBrainzClient::calculateDiscId(const MusicBrainzToc& toc) {
#if CDP_HAS_LIBDISCID
    if (isValidToc(toc)) {
        if (DiscId* disc = discid_new()) {
            // discid_put attend offsets[0] = lead-out, offsets[n] = piste n
            int offsets[kMaxTracks + 1] = {0};
            offsets[0] = toc.leadoutOffset;
            for (int number = toc.firstTrack; number <= toc.lastTrack; ++number) {
                offsets[number] = toc.offsets[static_cast<size_t>(number - toc.firstTrack)];
            }
            std::string id;
            if (discid_put(disc, toc.firstTrack, toc.lastTrack, offsets) != 0) {
                id = discid_get_id(disc);
            }
            discid_free(disc);
            if (!id.empty()) {
                return id;
            }
        }
    }
#endif
    return calculateDiscIdInternal(toc);
}

bool MusicBrainzClient::parseResponse(const std::string& body, const std::string& discId,
                                      MusicBrainzDiscInfo& info) {
    const json root = json::parse(body, nullptr, false);
    const json* releases = root.is_discarded() ? nullptr : arrayValue(root, "releases");
    if (!releases || releases->empty()) {
        return false;
    }

    const json& release = releases->front();
    MusicBrainzDiscInfo parsed;
    parsed.discId = discId;
    parsed.releaseId = stringValue(release, "id");
    parsed.album = stringValue(release, "title");

    const json* credits = arrayValue(release, "artist-credit");
    if (credits && !credits->empty()) {
        const json& credit = credits->front();
        parsed.artist = stringValue(credit, "name");
        if (parsed.artist.empty() && credit.is_object() && credit.contains("artist")) {
            parsed.artist = stringValue(credit["artist"], "name");
        }
    }

    if (const json* media = arrayValue(release, "media")) {
        if (const json* medium = selectMedium(*media, discId)) {
            if (const json* tracks = arrayValue(*medium, "tracks")) {
                for (const json& track : *tracks) {
                    std::string title = stringValue(track, "title");
                    if (title.empty() && track.is_object() && track.contains("recording")) {
                        title = stringValue(track["recording"], "title");
                    }
                    parsed.trackTitles.push_back(title);
                }
            }
        }
    }

    parsed.found = !parsed.album.empty() || !parsed.artist.empty() || !parsed.trackTitles.empty();
    if (!parsed.found) {
        return false;
    }
    info = std::move(parsed);
    return true;
}

bool MusicBrainzClient::loadFromCache(const std::string& discId, MusicBrainzDiscInfo& info) {
    if (discId.empty()) {
        return false;
    }
    std::ifstream in(cachePath(discId), std::ios::binary);
    if (!in.is_open()) {
        return false;
    }

    // Compatible avec les fichiers écrits par la version précédente
    const json data = json::parse(in, nullptr, false);
    if (data.is_discarded() || !data.is_object()) {
        return false;
    }

    MusicBrainzDiscInfo cached;
    cached.discId = discId;
    cached.artist = stringValue(data, "artist");
    cached.album = stringValue(data, "album");
    cached.releaseId = stringValue(data, "releaseid");
    if (const json* tracks = arrayValue(data, "tracks")) {
        for (const json& title : *tracks) {
            cached.trackTitles.push_back(title.is_string() ? title.get<std::string>() : std::string());
        }
    }
    cached.found = !cached.album.empty() || !cached.artist.empty() || !cached.trackTitles.empty();
    if (!cached.found) {
        return false;
    }
    info = std::move(cached);
    return true;
}

void MusicBrainzClient::saveToCache(const MusicBrainzDiscInfo& info) {
    if (!info.found || info.discId.empty()) {
        return;
    }
    const json data = {
        {"discid", info.discId},
        {"musicbrainzid", info.discId},
        {"releaseid", info.releaseId},
        {"artist", info.artist},
        {"album", info.album},
        {"tracks", info.trackTitles},
    };
    std::ofstream out(cachePath(info.discId), std::ios::binary | std::ios::trunc);
    if (out.is_open()) {
        out << data.dump(2, ' ', false, json::error_handler_t::replace) << '\n';
    }
}

bool MusicBrainzClient::fetchWithRetry(const FetchFunction& fetch,
                                       const std::vector<std::chrono::milliseconds>& delays,
                                       std::string& body, const std::atomic<bool>* cancel,
                                       bool repeatLastDelay, const FailureFunction& onFailure) {
    for (size_t attempt = 0; !isCancelled(cancel); ++attempt) {
        body.clear();
        const long status = fetch(body);
        if (status == 200) {
            return true;
        }
        // 404 : disque inconnu ; les autres 4xx ne changeront pas non plus
        const bool transient = status == 0 || status == 429 || status >= 500;
        const bool willRetry = transient && !isCancelled(cancel) && !delays.empty() &&
                               (repeatLastDelay || attempt < delays.size());
        if (onFailure && !isCancelled(cancel)) {
            onFailure(status, willRetry);
        }
        if (!willRetry ||
            !waitUnlessCancelled(delays[std::min(attempt, delays.size() - 1)], cancel)) {
            break;
        }
    }
    return false;
}

MusicBrainzDiscInfo MusicBrainzClient::queryDiscInfo(const std::string& discId,
                                                     const std::atomic<bool>* cancel,
                                                     const StatusFunction& onStatus) {
    MusicBrainzDiscInfo info;
    info.discId = discId;
    if (discId.empty()) {
        return info;
    }
    if (loadFromCache(discId, info)) {
        runtime_log::infof("[MusicBrainz] %s : fiche lue dans le cache", discId.c_str());
        return info;
    }
    runtime_log::infof("[MusicBrainz] %s : recherche en ligne", discId.c_str());
    // Le Disc ID ne contient que des caractères sûrs dans une URL
    // Serveur remplaçable (tests, diagnostic) : jamais d'appel réel depuis les tests
    const char* server = std::getenv("CDPLAT_IN3D_MUSICBRAINZ_SERVER");
    const std::string url = std::string(server && server[0] ? server : "https://musicbrainz.org") +
                            "/ws/2/discid/" + discId +
                            "?inc=artist-credits+recordings&fmt=json";
    std::string body;
    // Chaque tentative respecte la limite d'une requête par seconde
    const FetchFunction fetch = [&url, cancel](std::string& response) -> long {
        if (!waitForRequestSlot(cancel)) {
            return 0;
        }
        const long status = httpGet(url, response, cancel);
        // Page d'un portail captif ou réponse abîmée : à redemander
        return (status == 200 && !json::accept(response)) ? 0 : status;
    };
    const std::vector<std::chrono::milliseconds> delays = {
        std::chrono::seconds(2), std::chrono::seconds(5),
        std::chrono::seconds(15), std::chrono::seconds(30),
        std::chrono::seconds(45)};

    MusicBrainzStatus current = MusicBrainzStatus::None;
    const auto report = [&current, &onStatus, cancel](MusicBrainzStatus status) {
        if (status != current && !isCancelled(cancel)) {
            current = status;
            if (onStatus) {
                onStatus(status);
            }
        }
    };
    const auto started = std::chrono::steady_clock::now();
    const FailureFunction onFailure = [&report, started](long status, bool willRetry) {
        if (willRetry) {
            if (std::chrono::steady_clock::now() - started >= kSilentRetryPeriod) {
                report(MusicBrainzStatus::Unreachable);
            }
        } else if (status == 404) {
            report(MusicBrainzStatus::UnknownDisc);
        } else if (status == 0 || status == 429 || status >= 500) {
            report(MusicBrainzStatus::Unreachable);
        } else {
            report(MusicBrainzStatus::Rejected);
        }
    };

    report(MusicBrainzStatus::Searching);
    // Sans moyen d'annuler, la recherche doit finir d'elle-même
    const bool received = fetchWithRetry(fetch, delays, body, cancel, cancel != nullptr, onFailure);
    if (received && parseResponse(body, discId, info)) {
        saveToCache(info);
        runtime_log::infof("[MusicBrainz] %s : disque identifie", discId.c_str());
    } else {
        if (received) {
            report(MusicBrainzStatus::UnknownDisc);   // réponse sans aucune édition
        }
        runtime_log::warningf("[MusicBrainz] %s : %s", discId.c_str(),
                              isCancelled(cancel)                          ? "recherche annulee"
                              : current == MusicBrainzStatus::UnknownDisc  ? "disque inconnu"
                              : current == MusicBrainzStatus::Unreachable  ? "service injoignable"
                                                                           : "requete refusee");
    }
    return info;
}
