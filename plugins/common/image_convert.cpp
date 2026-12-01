#include "image_convert.h"

#include <webp/decode.h>

#include <algorithm>
#include <cstdint>
#include <vector>

// Copie privée de l'écriture PNG : le plugin 3D définit déjà la sienne
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace cdpui {

namespace {

constexpr int kMaxSourceSide = 6000;   // l'image vient du réseau

void appendPng(void* context, void* data, int size) {
    static_cast<std::string*>(context)->append(static_cast<const char*>(data),
                                               static_cast<size_t>(size));
}

} // namespace

bool isWebp(const std::string& bytes) {
    return bytes.size() >= 12 && bytes.compare(0, 4, "RIFF") == 0 &&
           bytes.compare(8, 4, "WEBP") == 0;
}

std::string webpToPng(const std::string& bytes) {
    const auto* data = reinterpret_cast<const uint8_t*>(bytes.data());
    WebPDecoderConfig config;
    if (!isWebp(bytes) || !WebPInitDecoderConfig(&config) ||
        WebPGetFeatures(data, bytes.size(), &config.input) != VP8_STATUS_OK ||
        config.input.has_animation) {
        return std::string();
    }
    const int width = config.input.width;
    const int height = config.input.height;
    if (width <= 0 || height <= 0 || width > kMaxSourceSide || height > kMaxSourceSide) {
        return std::string();
    }
    int outWidth = width;
    int outHeight = height;
    const int longest = std::max(width, height);
    if (longest > kMaxConvertedSide) {
        outWidth = std::max(1, (width * kMaxConvertedSide + longest / 2) / longest);
        outHeight = std::max(1, (height * kMaxConvertedSide + longest / 2) / longest);
        config.options.use_scaling = 1;
        config.options.scaled_width = outWidth;
        config.options.scaled_height = outHeight;
    }
    // Sans transparence, trois composantes suffisent : fichier plus léger
    const int channels = config.input.has_alpha ? 4 : 3;
    std::vector<uint8_t> pixels(static_cast<size_t>(outWidth) * outHeight * channels);
    config.output.colorspace = channels == 4 ? MODE_RGBA : MODE_RGB;
    config.output.is_external_memory = 1;
    config.output.u.RGBA.rgba = pixels.data();
    config.output.u.RGBA.stride = outWidth * channels;
    config.output.u.RGBA.size = pixels.size();
    const VP8StatusCode status = WebPDecode(data, bytes.size(), &config);
    WebPFreeDecBuffer(&config.output);
    if (status != VP8_STATUS_OK) {
        return std::string();
    }
    std::string png;
    if (!stbi_write_png_to_func(appendPng, &png, outWidth, outHeight, channels, pixels.data(),
                                outWidth * channels)) {
        return std::string();
    }
    return png;
}

} // namespace cdpui
