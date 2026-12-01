// Pochettes WebP : conversion en PNG, et cache qui ne garde que le PNG.
// Travaille dans un dossier temporaire : le cache de l'utilisateur est épargné.
#include "test_check.h"

#include "../plugins/common/cover_art_service.h"
#include "../plugins/common/image_convert.h"

#include <webp/encode.h>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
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
using cdpui::CoverArtService;
using cdpui::isWebp;
using cdpui::webpToPng;

namespace {

// Dégradé reconnaissable ; `alpha` : moitié gauche à demi transparente
std::vector<uint8_t> picture(int width, int height, bool alpha) {
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint8_t* p = &rgba[(static_cast<size_t>(y) * width + x) * 4];
            p[0] = static_cast<uint8_t>(x * 255 / width);
            p[1] = static_cast<uint8_t>(y * 255 / height);
            p[2] = 90;
            p[3] = static_cast<uint8_t>(alpha && x < width / 2 ? 128 : 255);
        }
    }
    return rgba;
}

std::string encodeWebp(const std::vector<uint8_t>& rgba, int width, int height) {
    uint8_t* output = nullptr;
    const size_t size = WebPEncodeLosslessRGBA(rgba.data(), width, height, width * 4, &output);
    std::string bytes(reinterpret_cast<const char*>(output), size);
    WebPFree(output);
    return bytes;
}

struct Decoded {
    int width{0}, height{0}, channels{0};
    std::vector<uint8_t> rgba;
};

Decoded decodePng(const std::string& bytes) {
    Decoded out;
    stbi_uc* pixels = stbi_load_from_memory(
        reinterpret_cast<const stbi_uc*>(bytes.data()), static_cast<int>(bytes.size()),
        &out.width, &out.height, &out.channels, 4);
    if (pixels) {
        out.rgba.assign(pixels, pixels + static_cast<size_t>(out.width) * out.height * 4);
        stbi_image_free(pixels);
    }
    return out;
}

void write(const fs::path& path, const std::string& bytes) {
    std::ofstream(path, std::ios::binary).write(bytes.data(),
                                                static_cast<std::streamsize>(bytes.size()));
}

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

size_t filesIn(const fs::path& directory) {
    size_t count = 0;
    for (const auto& entry : fs::directory_iterator(directory)) {
        count += entry.is_regular_file() ? 1 : 0;
    }
    return count;
}

} // namespace

int main() {
    // Sans perte : pixels identiques, transparence comprise
    const std::vector<uint8_t> source = picture(64, 48, true);
    const std::string webp = encodeWebp(source, 64, 48);
    CHECK(isWebp(webp));
    const std::string png = webpToPng(webp);
    CHECK(!png.empty() && !isWebp(png) && png.compare(1, 3, "PNG") == 0);
    const Decoded same = decodePng(png);
    CHECK(same.width == 64 && same.height == 48 && same.channels == 4);
    CHECK(same.rgba == source);
    // Sans transparence : trois composantes
    CHECK(decodePng(webpToPng(encodeWebp(picture(32, 32, false), 32, 32))).channels == 3);

    // Grande image : réduite, proportions conservées
    const Decoded reduced = decodePng(webpToPng(encodeWebp(picture(2000, 1000, false), 2000, 1000)));
    CHECK(reduced.width == cdpui::kMaxConvertedSide && reduced.height == 512);

    // Contenu illisible
    CHECK(webpToPng("").empty());
    CHECK(webpToPng("RIFF....WEBPdonnees abimees").empty());
    CHECK(webpToPng(webp.substr(0, webp.size() / 2)).empty());
    CHECK(webpToPng(png).empty());

    const fs::path root = fs::temp_directory_path() / "cdp_test_covers";
    fs::remove_all(root);
    fs::create_directories(root);
    const fs::path base = root / "cover_essai";

    // Récupération : seul le PNG est écrit
    CHECK(CoverArtService::saveCover(base, webp) == png);
    CHECK(fs::exists(root / "cover_essai.png") && filesIn(root) == 1);
    CHECK(CoverArtService::loadCachedCover(base) == png);

    // WebP laissé par une version précédente : converti, puis supprimé
    fs::remove(root / "cover_essai.png");
    write(root / "cover_essai.webp", webp);
    CHECK(CoverArtService::loadCachedCover(base) == png);
    CHECK(fs::exists(root / "cover_essai.png") && filesIn(root) == 1);

    // De même s'il porte l'extension .img
    fs::remove(root / "cover_essai.png");
    write(root / "cover_essai.img", webp);
    CHECK(CoverArtService::loadCachedCover(base) == png);
    CHECK(fs::exists(root / "cover_essai.png") && filesIn(root) == 1);

    // Un WebP oublié à côté du PNG disparaît aussi
    write(root / "cover_essai.webp", webp);
    CHECK(CoverArtService::loadCachedCover(base) == png);
    CHECK(filesIn(root) == 1);

    // JPEG et PNG ne sont pas modifiés
    fs::remove(root / "cover_essai.png");
    const std::string jpeg = std::string("\xFF\xD8\xFF", 3) + "contenu";
    CHECK(CoverArtService::saveCover(base, jpeg) == jpeg);
    CHECK(read(root / "cover_essai.jpg") == jpeg && filesIn(root) == 1);

    // WebP abîmé : rien n'est enregistré
    fs::remove(root / "cover_essai.jpg");
    CHECK(CoverArtService::saveCover(base, webp.substr(0, 20)).empty());
    CHECK(filesIn(root) == 0);

    fs::remove_all(root);
    return TEST_RESULT();
}
