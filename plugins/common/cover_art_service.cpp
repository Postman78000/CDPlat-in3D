#include "cover_art_service.h"
#include "image_convert.h"
#include "online/cover_index.h"
#include "../../core/platform_paths.h"

#include "../../core/curl_certificates.h"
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
    cdp::useSystemCertificates(curl);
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

fs::path withExtension(const fs::path& base, const char* extension) {
    fs::path path = base;
    path += extension;
    return path;
}

// Supprime les copies WebP d'une pochette, quelle que soit leur extension
void removeWebpCopies(const fs::path& base) {
    for (const char* extension : {".webp", ".img"}) {
        const fs::path path = withExtension(base, extension);
        if (isWebp(readImage(path))) {
            std::error_code ignored;
            fs::remove(path, ignored);
        }
    }
}

// Écriture complète ou rien : jamais de pochette tronquée dans le cache
bool writeWholeFile(const fs::path& path, const std::string& bytes) {
    const fs::path partial = withExtension(path, ".partiel");
    bool written = false;
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        written = !out.fail();
    }
    std::error_code error;
    if (written) {
        fs::rename(partial, path, error);
    }
    if (!written || error) {
        std::error_code ignored;
        fs::remove(partial, ignored);
        return false;
    }
    return true;
}

} // namespace

std::string CoverArtService::saveCover(const fs::path& base, const std::string& bytes) {
    const bool converted = isWebp(bytes);
    const std::string image = converted ? webpToPng(bytes) : bytes;
    const char* mime = mimeType(image);
    if (image.empty() || !mime) {
        return std::string();
    }
    const std::string type = mime;
    const char* extension = type == "image/png" ? ".png" : ".jpg";
    // L'ancien WebP n'est supprimé qu'une fois le nouveau fichier en place
    if (writeWholeFile(withExtension(base, extension), image) && converted) {
        removeWebpCopies(base);
    }
    return image;
}

std::string CoverArtService::loadCachedCover(const fs::path& base) {
    for (const char* extension : {".png", ".jpg", ".webp", ".img"}) {
        const std::string image = readImage(withExtension(base, extension));
        if (image.empty()) {
            continue;
        }
        if (isWebp(image)) {
            const std::string png = saveCover(base, image);
            if (png.empty()) {
                continue;       // illisible : la pochette sera retéléchargée
            }
            return png;
        }
        removeWebpCopies(base);
        return image;
    }
    return std::string();
}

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
        const fs::path base = cdp::coverDir() / ("cover_" + request.releaseId);
        // Chaque pochette dont l'artiste et l'album sont connus entre dans l'index commun :
        // le lecteur USB ne la retélécharge pas (EF-COV-06)
        const auto indexed = [&] {
            if (!request.artist.empty() && !request.album.empty()) {
                cdp::CoverIndex().record(cdp::coverKey(request.artist, request.album),
                                         "cover_" + request.releaseId);
            }
        };
        const std::string cached = loadCachedCover(base);
        if (!cached.empty()) {
            indexed();
            return cached;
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
            // Un WebP est converti avant d'entrer dans le cache
            const std::string image = saveCover(base, transfer.body);
            if (!image.empty()) {
                indexed();
                return image;
            }
        }
    }

    // Repli : pochette fournie localement
    const std::string name = underscored(request.artist) + "_" + underscored(request.album) + ".png";
    const std::string local =
        readImage(cdp::pathFromUtf8("plugins/player_champagne/ressources/covers/" + name));
    // Fichier fourni par l'utilisateur : converti en mémoire, sans y toucher
    return isWebp(local) ? webpToPng(local) : local;
}

} // namespace cdpui
