#include "station_directory.h"

#include "files.h"
#include "core/platform.h"

#include "core/curl_certificates.h"
#include <curl/curl.h>

#if CDP_OS_WINDOWS
  #include <winsock2.h>
  #include <ws2tcpip.h>
#else
  #include <netdb.h>
  #include <sys/socket.h>
#endif

#include <algorithm>
#include <chrono>
#include <mutex>
#include <random>
#include <set>

#ifndef CDP_VERSION
  #define CDP_VERSION "0"
#endif

namespace fs = std::filesystem;

namespace webradio {

const char* userAgent() { return "CDPlat-in3D-WebRadio/" CDP_VERSION; }

namespace {

struct Download {
    std::string* body;
    size_t maxBytes;
    const std::atomic<bool>* cancel;
};

size_t onData(char* data, size_t size, size_t count, void* user) {
    auto* download = static_cast<Download*>(user);
    const size_t bytes = size * count;
    if (download->body->size() + bytes > download->maxBytes) {
        return 0;
    }
    download->body->append(data, bytes);
    return bytes;
}

int onProgress(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const auto* download = static_cast<Download*>(user);
    return download->cancel && download->cancel->load() ? 1 : 0;
}

class CurlClient : public IHttpClient {
public:
    explicit CurlClient(const std::atomic<bool>* cancel) : cancel_(cancel) {
        static std::once_flag once;
        std::call_once(once, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });
    }

    bool get(const std::string& url, std::string& body, std::string& error, long timeoutS,
             size_t maxBytes) override {
        body.clear();
        CURL* curl = curl_easy_init();
        if (!curl) {
            error = "libcurl indisponible";
            return false;
        }
        Download download{&body, maxBytes, cancel_};
        cdp::useSystemCertificates(curl);
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_USERAGENT, userAgent());
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &download);
        curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, onProgress);
        curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &download);
        curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, timeoutS);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        // Seuls les protocoles du Web : une adresse de l'annuaire ne doit pas
        // faire lire un fichier local
        curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
        curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
        const CURLcode code = curl_easy_perform(curl);
        long status = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        curl_easy_cleanup(curl);
        if (code != CURLE_OK) {
            error = curl_easy_strerror(code);
            return false;
        }
        if (status < 200 || status >= 300) {
            error = "réponse HTTP " + std::to_string(status);
            return false;
        }
        return true;
    }

private:
    const std::atomic<bool>* cancel_;
};

bool isUuid(const std::string& text) {
    return !text.empty() && text.size() <= 64 &&
           std::all_of(text.begin(), text.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                      (c >= 'A' && c <= 'F') || c == '-';
           });
}

} // namespace

std::unique_ptr<IHttpClient> makeCurlClient(const std::atomic<bool>* cancel) {
    return std::make_unique<CurlClient>(cancel);
}

std::vector<std::string> resolveMirrors() {
#if CDP_OS_WINDOWS
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        return {"https://all.api.radio-browser.info"};
    }
#endif
    std::set<std::string> names;
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* result = nullptr;
    if (getaddrinfo("all.api.radio-browser.info", "443", &hints, &result) == 0) {
        for (const addrinfo* entry = result; entry; entry = entry->ai_next) {
            // Le nom du serveur est nécessaire à la vérification du certificat
            char host[NI_MAXHOST] = {};
            if (getnameinfo(entry->ai_addr, static_cast<socklen_t>(entry->ai_addrlen), host,
                            sizeof(host), nullptr, 0, NI_NAMEREQD) == 0) {
                const std::string name = host;
                const std::string suffix = ".radio-browser.info";
                if (name.size() > suffix.size() &&
                    name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
                    names.insert("https://" + name);
                }
            }
        }
        freeaddrinfo(result);
    }
#if CDP_OS_WINDOWS
    WSACleanup();
#endif
    std::vector<std::string> mirrors(names.begin(), names.end());
    std::mt19937 random(std::random_device{}());
    std::shuffle(mirrors.begin(), mirrors.end(), random);
    // Dernier recours : le nom commun
    mirrors.push_back("https://all.api.radio-browser.info");
    return mirrors;
}

std::vector<Station> parseStations(const nlohmann::json& response) {
    std::vector<Station> out;
    if (!response.is_array()) {
        return out;
    }
    for (const nlohmann::json& item : response) {
        Station station = Station::fromJson(item);
        if (station.valid()) {
            out.push_back(std::move(station));
        }
    }
    return out;
}

std::vector<Country> parseCountries(const nlohmann::json& response) {
    std::vector<Country> out;
    if (!response.is_array()) {
        return out;
    }
    for (const nlohmann::json& item : response) {
        if (!item.is_object()) {
            continue;
        }
        Country country;
        const auto code = item.find("iso_3166_1");
        if (code == item.end() || !code->is_string()) {
            continue;
        }
        country.code = code->get<std::string>();
        const auto name = item.find("name");
        if (name != item.end() && name->is_string()) {
            country.name = name->get<std::string>();
        }
        const auto count = item.find("stationcount");
        if (count != item.end() && count->is_number()) {
            country.stationCount = count->get<int>();
        }
        if (isCountryCode(country.code)) {
            out.push_back(std::move(country));
        }
    }
    return out;
}

StationDirectory::StationDirectory(IHttpClient& http, fs::path cacheDir,
                                   const EngineConfig& config, Mirrors mirrors)
    : http_(http), cacheDir_(std::move(cacheDir)), config_(config),
      mirrors_(mirrors ? std::move(mirrors) : Mirrors(resolveMirrors)) {}

bool StationDirectory::request(const std::string& path, std::string& body, std::string& error,
                               size_t maxBytes) {
    if (servers_.empty()) {
        servers_ = mirrors_();
    }
    // Au plus trois serveurs ; celui qui répond reste en tête
    const size_t attempts = std::min<size_t>(3, servers_.size());
    for (size_t i = 0; i < attempts; ++i) {
        if (http_.get(servers_.front() + path, body, error, maxBytes > 8u * 1024 * 1024 ? 60 : 10, maxBytes)) {
            return true;
        }
        std::rotate(servers_.begin(), servers_.begin() + 1, servers_.end());
    }
    if (attempts == 0) {
        error = "aucun serveur d'annuaire";
    }
    // La résolution sera refaite au prochain essai (réseau rétabli)
    servers_.clear();
    return false;
}

Source StationDirectory::cached(const std::string& file, const std::string& path,
                                nlohmann::json& out, std::string& error, size_t maxBytes) {
    const fs::path cache = cacheDir_ / file;
    std::string content;
    nlohmann::json stored;
    if (readFile(cache, content)) {
        stored = nlohmann::json::parse(content, nullptr, false);
    }
    const bool usable = stored.is_array() && !stored.empty();
    if (usable) {
        std::error_code code;
        const auto written = fs::last_write_time(cache, code);
        if (!code) {
            const double hours = std::chrono::duration<double, std::ratio<3600>>(
                                     fs::file_time_type::clock::now() - written)
                                     .count();
            if (hours < config_.cacheHours) {
                out = std::move(stored);
                return Source::Cache;
            }
        }
    }
    std::string body;
    if (request(path, body, error, maxBytes)) {
        nlohmann::json fresh = nlohmann::json::parse(body, nullptr, false);
        if (fresh.is_array() && !fresh.empty()) {
            writeFileAtomic(cache, body);
            out = std::move(fresh);
            return Source::Network;
        }
        error = "réponse de l'annuaire inexploitable";
    }
    if (usable) {
        out = std::move(stored);
        return Source::StaleCache;
    }
    return Source::None;
}

Source StationDirectory::stations(const std::string& country, std::vector<Station>& out,
                                  std::string& error) {
    out.clear();
    if (!isCountryCode(country)) {
        error = "code de pays invalide";
        return Source::None;
    }
    nlohmann::json response;
    const Source source = cached(
        "stations_" + country + ".json",
        "/json/stations/search?countrycode=" + country +
            "&hidebroken=true&order=clickcount&reverse=true&limit=500",
        response, error);
    out = parseStations(response);
    return source;
}

Source StationDirectory::countries(std::vector<Country>& out, std::string& error) {
    nlohmann::json response;
    const Source source = cached("countries.json", "/json/countries", response, error);
    out = parseCountries(response);
    return source;
}

Source StationDirectory::fullList(const std::string& country, std::vector<Station>& out,
                                  std::string& error) {
    out.clear();
    if (!isCountryCode(country)) {
        error = "code de pays invalide";
        return Source::None;
    }
    nlohmann::json response;
    const Source source = cached(
        "stations_tout_" + country + ".json",
        "/json/stations/search?countrycode=" + country +
            "&hidebroken=true&order=name&limit=100000",
        response, error, 64u * 1024 * 1024);
    out = composeFullList(parseStations(response), config_);
    return source;
}

Source StationDirectory::band(const std::string& country, Band& out, std::string& error) {
    std::vector<Station> all;
    const Source source = stations(country, all, error);
    out = composeBand(country, all, config_);
    return source;
}

bool StationDirectory::refresh(const std::string& uuid, Station& out, std::string& error) {
    if (!isUuid(uuid)) {
        error = "identifiant de station invalide";
        return false;
    }
    std::string body;
    if (!request("/json/stations/byuuid?uuids=" + uuid, body, error)) {
        return false;
    }
    const std::vector<Station> found =
        parseStations(nlohmann::json::parse(body, nullptr, false));
    if (found.empty()) {
        error = "station absente de l'annuaire";
        return false;
    }
    out = found.front();
    out.genre = genreOf(out, config_);
    return true;
}

void StationDirectory::countClick(const std::string& uuid) {
    if (config_.countClicks && isUuid(uuid)) {
        std::string body, error;
        request("/json/url/" + uuid, body, error);
    }
}

} // namespace webradio
