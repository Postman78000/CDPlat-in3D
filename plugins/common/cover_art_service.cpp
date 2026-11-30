#include "cover_art_service.h"
#include "../../core/platform_paths.h"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace fs = std::filesystem;

namespace cdpui {

namespace {

constexpr size_t kMaxImageBytes = 8 * 1024 * 1024;

const char* mimeType(const std::string& data) {
    const auto byte = [&data](size_t i) { return static_cast<unsigned char>(data[i]); };
    if (data.size() >= 4 && byte(0) == 0x89 && data.compare(1, 3, "PNG") == 0) {
        return "image/png";
    }
    if (data.size() >= 3 && byte(0) == 0xFF && byte(1) == 0xD8 && byte(2) == 0xFF) {
        return "image/jpeg";
    }
    if (data.size() >= 12 && data.compare(0, 4, "RIFF") == 0 && data.compare(8, 4, "WEBP") == 0) {
        return "image/webp";
    }
    return nullptr;
}

std::string base64(const std::string& data) {
    static const char* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        const size_t remaining = data.size() - i;
        const auto byte = [&](size_t k) {
            return k < remaining ? static_cast<unsigned int>(static_cast<unsigned char>(data[i + k])) : 0u;
        };
        const unsigned int block = (byte(0) << 16) | (byte(1) << 8) | byte(2);
        out.push_back(alphabet[(block >> 18) & 0x3f]);
        out.push_back(alphabet[(block >> 12) & 0x3f]);
        out.push_back(remaining > 1 ? alphabet[(block >> 6) & 0x3f] : '=');
        out.push_back(remaining > 2 ? alphabet[block & 0x3f] : '=');
    }
    return out;
}

// Contenu du fichier si c'est une image reconnue et de taille raisonnable
std::string readImage(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        return std::string();
    }
    std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return data.size() <= kMaxImageBytes && mimeType(data) ? data : std::string();
}

struct Transfer {
    std::string body;
    const std::atomic<uint64_t>* current{nullptr};
    const std::atomic<bool>* stopping{nullptr};
    uint64_t generation{0};
};

size_t appendBody(char* data, size_t size, size_t count, void* user) {
    Transfer* transfer = static_cast<Transfer*>(user);
    if (transfer->body.size() + size * count > kMaxImageBytes) {
        return 0;
    }
    transfer->body.append(data, size * count);
    return size * count;
}

int abortWhenStale(void* user, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    const Transfer* transfer = static_cast<const Transfer*>(user);
    return (transfer->stopping->load() || transfer->current->load() != transfer->generation) ? 1 : 0;
}

bool download(const std::string& url, Transfer& transfer) {
    CURL* curl = curl_easy_init();
    if (!curl) {
        return false;
    }
    transfer.body.clear();
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "CDPlayer-CDPlat-in3D/2.0");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, appendBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, abortWhenStale);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &transfer);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    const CURLcode result = curl_easy_perform(curl);
    curl_easy_cleanup(curl);
    return result == CURLE_OK && mimeType(transfer.body) != nullptr;
}

std::string underscored(std::string text) {
    std::replace_if(text.begin(), text.end(),
                    [](char c) { return c == ' ' || c == '/' || c == '\\' || c == ':'; }, '_');
    return text;
}

} // namespace

std::string CoverArtService::toDataUri(const std::string& bytes) {
    const char* mime = mimeType(bytes);
    return mime ? "data:" + std::string(mime) + ";base64," + base64(bytes) : std::string();
}

bool CoverArtService::isValidReleaseId(const std::string& releaseId) {
    return !releaseId.empty() && releaseId.size() <= 64 &&
           std::all_of(releaseId.begin(), releaseId.end(), [](unsigned char c) {
               return std::isalnum(c) || c == '-';
           });
}

CoverArtService::CoverArtService(Callback onCover) : onCover_(std::move(onCover)) {
    curl_global_init(CURL_GLOBAL_DEFAULT);
    worker_ = std::thread(&CoverArtService::run, this);
}

CoverArtService::~CoverArtService() {
    stop();
    curl_global_cleanup();
}

void CoverArtService::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stopping_ = true;
    }
    wakeUp_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void CoverArtService::request(const std::string& releaseId, const std::string& artist,
                              const std::string& album) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_ = Request{releaseId, artist, album, ++generation_};
        hasPending_ = true;
    }
    wakeUp_.notify_all();
}

void CoverArtService::clear() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ++generation_;
        hasPending_ = false;
    }
    onCover_(std::string());
}

void CoverArtService::run() {
    for (;;) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wakeUp_.wait(lock, [this] { return stopping_ || hasPending_; });
            if (stopping_) {
                return;
            }
            request = pending_;
            hasPending_ = false;
        }
        const std::string image = resolve(request);
        if (!isStale(request.generation)) {
            onCover_(image);
        }
    }
}

std::string CoverArtService::resolve(const Request& request) {
    if (isValidReleaseId(request.releaseId)) {
        const std::string base = "cover_" + request.releaseId;
        for (const char* extension : {".png", ".jpg", ".webp", ".img"}) {
            std::string image = readImage(cdp::cacheFile(base + extension));
            if (!image.empty()) {
                return image;
            }
        }

        Transfer transfer;
        transfer.current = &generation_;
        transfer.stopping = &stopping_;
        transfer.generation = request.generation;
        const std::string root = "https://coverartarchive.org/release/" + request.releaseId;
        for (const char* suffix : {"/front.png", "/front.jpg", "/front"}) {
            if (isStale(request.generation)) {
                return std::string();
            }
            if (!download(root + suffix, transfer)) {
                continue;
            }
            const std::string mime = mimeType(transfer.body);
            const char* extension = mime == "image/png"    ? ".png"
                                    : mime == "image/jpeg" ? ".jpg"
                                                           : ".webp";
            std::ofstream out(cdp::cacheFile(base + extension), std::ios::binary | std::ios::trunc);
            out.write(transfer.body.data(), static_cast<std::streamsize>(transfer.body.size()));
            return transfer.body;
        }
    }

    // Repli : pochette fournie localement
    const std::string name = underscored(request.artist) + "_" + underscored(request.album) + ".png";
    return readImage(cdp::pathFromUtf8("plugins/player_champagne/ressources/covers/" + name));
}

} // namespace cdpui
