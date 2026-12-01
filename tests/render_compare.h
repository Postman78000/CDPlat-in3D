#pragma once

// Captures et comparaison aux images de référence des tests de rendu

#include "test_check.h"

#include "gles_core/gl_window.h"
#include "gles_core/quality.h"
#include "core/platform_paths.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

struct RenderOptions {
    std::filesystem::path output;
    std::filesystem::path references;
    bool update{false};
    // Écart moyen toléré, en niveaux sur 255 ; le rendu logiciel filtre les
    // textures autrement que le GPU des références
    double maxDifference{2.0};
};

inline RenderOptions parseRenderOptions(int argc, char* argv[], const char* references) {
    RenderOptions options;
    options.references = cdp::pathFromUtf8(references);
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output" && i + 1 < argc) {
            options.output = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--update") {
            options.update = true;
        }
    }
    return options;
}

inline void prepareComparison(RenderOptions& options, const cdp3d::GlWindow& window) {
    if (cdp3d::isSoftwareRenderer(window.glString(GL_RENDERER))) {
        options.maxDifference = 2.5;
    }
    if (!options.output.empty()) {
        std::filesystem::create_directories(options.output);
    }
    if (options.update) {
        std::filesystem::create_directories(options.references);
    }
}

// Image affichée, puis présentée
inline cdp3d::ImageData grab(cdp3d::GlWindow& window) {
    cdp3d::gl.Finish();
    const cdp3d::ImageData image = window.readPixels();
    CHECK(cdp3d::gl.GetError() == GL_NO_ERROR);
    window.swap();
    return image;
}

inline double difference(const cdp3d::ImageData& a, const cdp3d::ImageData& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.empty()) {
        return 255;
    }
    double sum = 0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 != 3) {
            sum += std::abs(static_cast<int>(a.rgba[i]) - static_cast<int>(b.rgba[i]));
        }
    }
    return sum / (static_cast<double>(a.width) * a.height * 3);
}

// Moyenne par blocs de 2x2 : références plus légères, moins sensibles au GPU
inline cdp3d::ImageData half(const cdp3d::ImageData& in) {
    cdp3d::ImageData out;
    out.resize(in.width / 2, in.height / 2);
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            for (int c = 0; c < 4; ++c) {
                out.at(x, y)[c] = static_cast<uint8_t>(
                    (in.at(2 * x, 2 * y)[c] + in.at(2 * x + 1, 2 * y)[c] +
                     in.at(2 * x, 2 * y + 1)[c] + in.at(2 * x + 1, 2 * y + 1)[c] + 2) / 4);
            }
        }
    }
    return out;
}

inline void check(const RenderOptions& options, const std::string& name,
                  const cdp3d::ImageData& image) {
    const auto save = [](const std::filesystem::path& path, const cdp3d::ImageData& data) {
        return stbi_write_png(cdp::pathToUtf8(path).c_str(), data.width, data.height, 4,
                              data.rgba.data(), data.width * 4) != 0;
    };
    if (!options.output.empty()) {
        CHECK(save(options.output / (name + ".png"), image));
    }
    const std::filesystem::path file = options.references / (name + ".png");
    const cdp3d::ImageData small = half(image);
    if (options.update) {
        CHECK(save(file, small));
        return;
    }
    if (!std::filesystem::exists(file)) {
        std::printf("%-24s pas de reference\n", name.c_str());
        return;
    }
    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels =
        stbi_load(cdp::pathToUtf8(file).c_str(), &width, &height, &channels, 4);
    cdp3d::ImageData reference;
    if (pixels) {
        reference.resize(width, height);
        std::copy(pixels, pixels + reference.rgba.size(), reference.rgba.begin());
        stbi_image_free(pixels);
    }
    const double gap = difference(small, reference);
    std::printf("%-24s ecart moyen %.2f\n", name.c_str(), gap);
    CHECK(gap <= options.maxDifference);
}
