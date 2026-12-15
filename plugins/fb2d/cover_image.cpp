#include "cover_image.h"

#include <algorithm>
#include <cmath>

// Copies privées des décodeurs : les autres modules définissent déjà les leurs
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STB_IMAGE_RESIZE_STATIC
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#include <stb_image_resize2.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace fb2d {

Image decodeCover(const std::string& bytes, int width, int height) {
    Image result;
    if (width <= 0 || height <= 0) {
        return result;
    }
    int w = 0, h = 0, channels = 0;
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    const int size = static_cast<int>(bytes.size());
    if (!stbi_info_from_memory(data, size, &w, &h, &channels) || w <= 0 || h <= 0 || w > 6000 || h > 6000) {
        return result;
    }
    stbi_uc* pixels = stbi_load_from_memory(data, size, &w, &h, &channels, 4);
    if (!pixels) {
        return result;
    }
    const double fit = std::min(static_cast<double>(width) / w, static_cast<double>(height) / h);
    const int scaledW = std::max(1, static_cast<int>(std::lround(w * fit)));
    const int scaledH = std::max(1, static_cast<int>(std::lround(h * fit)));
    result.resize(width, height);
    stbir_resize_uint8_srgb(pixels, w, h, 0, result.at((width - scaledW) / 2, (height - scaledH) / 2),
                            scaledW, scaledH, width * 4, STBIR_RGBA);
    stbi_image_free(pixels);
    // L'image réduite est posée dans une image transparente : seule sa zone est opaque
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const bool inside = x >= (width - scaledW) / 2 && x < (width - scaledW) / 2 + scaledW &&
                                y >= (height - scaledH) / 2 && y < (height - scaledH) / 2 + scaledH;
            if (!inside) {
                result.at(x, y)[3] = 0;
            }
        }
    }
    return result;
}

} // namespace fb2d
