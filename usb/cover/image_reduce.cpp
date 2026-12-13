#include "image_reduce.h"

// Copies privées des décodeur et encodeur : les autres modules définissent déjà les leurs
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
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace cdpusb {

namespace {

constexpr int kMaxSide = 8192;
constexpr long long kMaxPixels = 40LL * 1000 * 1000;

void append(void* context, void* data, int size) {
    static_cast<std::string*>(context)->append(static_cast<const char*>(data), static_cast<size_t>(size));
}

} // namespace

int coverSideFor(int displayPixels) {
    for (const int side : kCoverSides) {
        if (side >= displayPixels) {
            return side;
        }
    }
    return kStoredCoverSide;
}

std::string coverVariantName(const std::string& cacheName, int side) {
    return side >= kStoredCoverSide ? cacheName : cacheName + "_" + std::to_string(side);
}

std::string reduceCoverBytes(const std::string& bytes, int maxSide) {
    const unsigned char* data = reinterpret_cast<const unsigned char*>(bytes.data());
    const bool png = bytes.size() >= 8 && data[0] == 0x89 && bytes.compare(1, 3, "PNG") == 0;
    const bool jpeg = bytes.size() >= 3 && data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF;
    if (!png && !jpeg) {
        return bytes.size() <= kMaxStoredCoverBytes ? bytes : std::string();
    }
    int width = 0, height = 0, channels = 0;
    if (!stbi_info_from_memory(data, static_cast<int>(std::min<size_t>(bytes.size(), 0x7FFFFFFF)), &width, &height,
                               &channels)) {
        return std::string();
    }
    if (width <= 0 || height <= 0 || width > kMaxSide || height > kMaxSide ||
        static_cast<long long>(width) * height > kMaxPixels) {
        return std::string();
    }
    if (std::max(width, height) <= maxSide) {
        return bytes.size() <= kMaxStoredCoverBytes ? bytes : std::string();
    }
    uint8_t* pixels = stbi_load_from_memory(data, static_cast<int>(bytes.size()), &width, &height, &channels, 4);
    if (!pixels) {
        return std::string();
    }
    const double scale = static_cast<double>(maxSide) / std::max(width, height);
    const int w = std::max(1, static_cast<int>(std::lround(width * scale)));
    const int h = std::max(1, static_cast<int>(std::lround(height * scale)));
    std::vector<uint8_t> small(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        const int y0 = static_cast<int>(static_cast<long long>(y) * height / h);
        const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<long long>(y + 1) * height / h));
        for (int x = 0; x < w; ++x) {
            const int x0 = static_cast<int>(static_cast<long long>(x) * width / w);
            const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<long long>(x + 1) * width / w));
            unsigned long long sum[4] = {0, 0, 0, 0};
            for (int sy = y0; sy < y1; ++sy) {
                for (int sx = x0; sx < x1; ++sx) {
                    const uint8_t* p = pixels + (static_cast<size_t>(sy) * width + sx) * 4;
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            const unsigned long long count = static_cast<unsigned long long>(y1 - y0) * (x1 - x0);
            uint8_t* out = &small[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 4; ++c) {
                out[c] = static_cast<uint8_t>((sum[c] + count / 2) / count);
            }
        }
    }
    stbi_image_free(pixels);
    // Toujours en PNG : l'encodeur JPEG de stb décale des valeurs négatives (comportement indéfini
    // relevé par UBSan), et une pochette de 512 pixels en PNG reste très en deçà des 8 Mo
    std::string encoded;
    const bool written = stbi_write_png_to_func(append, &encoded, w, h, 4, small.data(), w * 4) != 0;
    return written && !encoded.empty() && encoded.size() <= kMaxStoredCoverBytes ? encoded : std::string();
}

} // namespace cdpusb
