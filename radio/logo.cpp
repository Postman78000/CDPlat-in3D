#include "logo.h"

#include "files.h"
#include "playlist.h"
#include "plugins/common/image_convert.h"

#include <algorithm>

namespace webradio {

namespace {

bool isPng(const std::string& b) { return b.compare(0, 8, "\x89PNG\r\n\x1A\n", 8) == 0; }
bool isJpeg(const std::string& b) {
    return b.size() > 3 && static_cast<unsigned char>(b[0]) == 0xFF &&
           static_cast<unsigned char>(b[1]) == 0xD8;
}

uint32_t little(const std::string& b, size_t at, int bytes) {
    uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; --i) {
        value = (value << 8) | static_cast<unsigned char>(b[at + i]);
    }
    return value;
}

// Plus grande image PNG d'un fichier ICO ; les images BMP sont ignorées
std::string pngFromIco(const std::string& b) {
    if (b.size() < 6 || little(b, 0, 2) != 0 || little(b, 2, 2) != 1) {
        return {};
    }
    const uint32_t count = little(b, 4, 2);
    std::string best;
    for (uint32_t i = 0; i < count && 6 + 16 * (i + 1) <= b.size(); ++i) {
        const size_t entry = 6 + 16 * i;
        const uint64_t length = little(b, entry + 8, 4);
        const uint64_t offset = little(b, entry + 12, 4);
        if (offset + length <= b.size() && length > best.size()) {
            const std::string image = b.substr(offset, length);
            if (isPng(image)) {
                best = image;
            }
        }
    }
    return best;
}

bool safeName(const std::string& uuid) {
    return !uuid.empty() && uuid.size() <= 64 &&
           std::all_of(uuid.begin(), uuid.end(), [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                      (c >= 'A' && c <= 'Z') || c == '-';
           });
}

} // namespace

std::string usableImage(const std::string& bytes) {
    if (bytes.size() > kMaxLogoBytes) {
        return {};
    }
    if (isPng(bytes) || isJpeg(bytes)) {
        return bytes;
    }
    if (cdpui::isWebp(bytes)) {
        return cdpui::webpToPng(bytes);
    }
    return pngFromIco(bytes);
}

std::string loadLogo(const Station& station, const std::filesystem::path& directory,
                     IHttpClient& http) {
    const bool cacheable = safeName(station.uuid);
    std::string content;
    if (cacheable && readFile(directory / station.uuid, content)) {
        return content;
    }
    if (!isWebUrl(station.favicon)) {
        return {};
    }
    std::string body, error;
    if (!http.get(station.favicon, body, error, 10, kMaxLogoBytes)) {
        return {};
    }
    const std::string image = usableImage(body);
    if (cacheable && !image.empty()) {
        writeFileAtomic(directory / station.uuid, image);
    }
    return image;
}

} // namespace webradio
