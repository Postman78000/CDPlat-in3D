#include "finish.h"

#include "../../../core/platform.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <memory>
#include <vector>

// Copie privée du décodeur : le plugin et les tests définissent déjà la leur
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;

namespace cdp3d {

namespace {

constexpr int kSourceSide = 2048;

// Image carrée de 2048 pixels, en RVBA
bool readTexture(const BytesReader& read, const std::string& name, ImageData& image,
                 std::string& error) {
    std::string bytes;
    if (!read(name, bytes)) {
        bytes.clear();
    }
    const auto* data = reinterpret_cast<const stbi_uc*>(bytes.data());
    const int length = static_cast<int>(bytes.size());
    int width = 0, height = 0, channels = 0;
    // Dimensions vérifiées avant le décodage
    if (bytes.empty() || !stbi_info_from_memory(data, length, &width, &height, &channels) ||
        width != kSourceSide || height != kSourceSide) {
        error = "texture absente ou de taille inattendue : " + name;
        return false;
    }
    stbi_uc* pixels = stbi_load_from_memory(data, length, &width, &height, &channels, 4);
    if (!pixels) {
        error = "texture illisible : " + name;
        return false;
    }
    image.resize(width, height);
    std::copy(pixels, pixels + image.rgba.size(), image.rgba.begin());
    stbi_image_free(pixels);
    return true;
}

// Moyenne par blocs de 2x2 : la texture reste raccordable
ImageData halved(const ImageData& in) {
    ImageData out;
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

void shrink(ImageData& image, int size) {
    while (image.width > size && image.width >= 2) {
        image = halved(image);
    }
}

} // namespace

bool parseFinish(const std::string& name, Finish& finish) {
    std::string word;
    for (const char c : name) {
        const unsigned char byte = static_cast<unsigned char>(c);
        if (std::isalpha(byte)) {
            word += static_cast<char>(std::tolower(byte));
        } else if (!std::isspace(byte)) {
            return false;
        }
    }
    if (word == "champagne") {
        finish = Finish::Champagne;
    } else if (word == "argent" || word == "argente") {
        finish = Finish::Silver;
    } else if (word == "noir") {
        finish = Finish::Black;
    } else {
        return false;
    }
    return true;
}

const char* finishName(Finish finish) {
    switch (finish) {
        case Finish::Silver: return "argent";
        case Finish::Black: return "noir";
        case Finish::Champagne: break;
    }
    return "champagne";
}

Finish resolveFinish(const std::string& requested, const fs::path& installed) {
    Finish finish = Finish::Champagne;
    if (parseFinish(requested, finish)) {
        return finish;
    }
    std::ifstream in(installed, std::ios::binary);
    std::string word;
    if (in >> word) {
        // Marque d'ordre des octets ajoutée par certains éditeurs
        if (word.rfind("\xEF\xBB\xBF", 0) == 0) {
            word.erase(0, 3);
        }
        parseFinish(word, finish);
    }
    return finish;
}

fs::path installedFinishFile(const fs::path& executableDir) {
#if CDP_OS_LINUX
    (void)executableDir;
    return "/etc/cdplat-in3d/finition";
#else
    return executableDir / "finition.txt";
#endif
}

FinishStyle finishStyle(Finish finish) {
    switch (finish) {
        case Finish::Silver:
            return {Rgb::bytes(178, 180, 183), Rgb::bytes(248, 250, 255),
                    Rgb::bytes(42, 46, 52), 0.68f, Rgb::bytes(48, 52, 58), 1.0f, 1.0f};
        case Finish::Black:
            return {Rgb::bytes(28, 28, 30), Rgb::bytes(235, 238, 245),
                    Rgb::bytes(205, 208, 214), 0.72f, Rgb::bytes(176, 180, 188), 1.35f, 3.2f};
        case Finish::Champagne:
            break;
    }
    return {Rgb::bytes(196, 176, 140), Rgb::bytes(255, 240, 209),
            Rgb::bytes(70, 48, 20), 150.0f / 255.0f, Rgb::bytes(62, 50, 32), 1.0f, 1.0f};
}

bool loadFinishTextures(const BytesReader& read, Finish finish, int size, bool withNormals,
                        FinishTextures& out, std::string& error) {
    const std::string base = std::string("metal_brosse_") + finishName(finish) + "_2048";
    FinishTextures textures;
    ImageData roughness;
    if (!readTexture(read, base + ".png", textures.surface, error) ||
        !readTexture(read, base + "_rugosite.png", roughness, error)) {
        return false;
    }
    // La rugosité voyage dans la composante alpha : une texture de moins
    double sum[3] = {0, 0, 0};
    for (size_t i = 0; i < textures.surface.rgba.size(); i += 4) {
        textures.surface.rgba[i + 3] = roughness.rgba[i];
        for (int c = 0; c < 3; ++c) {
            sum[c] += textures.surface.rgba[i + c];
        }
    }
    const double count = 255.0 * (textures.surface.rgba.size() / 4);
    textures.average = {static_cast<float>(sum[0] / count), static_cast<float>(sum[1] / count),
                        static_cast<float>(sum[2] / count)};
    shrink(textures.surface, size);
    if (withNormals) {
        if (!readTexture(read, "metal_brosse_2048_normales.png", textures.normals, error)) {
            return false;
        }
        shrink(textures.normals, size);
    }
    out = std::move(textures);
    return true;
}

bool loadFinishTextures(const fs::path& directory, Finish finish, int size, bool withNormals,
                        FinishTextures& out, std::string& error) {
    return loadFinishTextures(
        [&directory](const std::string& name, std::string& bytes) {
            std::ifstream in(directory / name, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
            return !bytes.empty();
        },
        finish, size, withNormals, out, error);
}

bool loadPackFinishTextures(const std::string& folder, Finish finish, int size, bool withNormals,
                            FinishTextures& out, std::string& error) {
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    if (!resources) {
        error = "pack d'interface indisponible";
        return false;
    }
    return loadFinishTextures(
        [&](const std::string& name, std::string& bytes) {
            cdpack::Bytes data;
            std::string detail;
            if (!resources->bytes(folder + "/" + name, data, detail)) {
                return false;
            }
            bytes.assign(data.begin(), data.end());
            return true;
        },
        finish, size, withNormals, out, error);
}

} // namespace cdp3d
