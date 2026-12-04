// Exporte, une seule fois, les images d'apparence calculées autrefois au démarrage : brossage des
// touches (3 qualités) et concentrique (2 tailles), matcap, ombre, halos et une image par icône
// (cases de 128 pixels, trois jeux). Les images sont celles du calcul d'origine, au pixel près.
// Usage : export_textures <dossier ui/>
// Le calcul reste dans texgen.cpp, pour cet outil et pour test_ui_textures, qui vérifie que les
// images du pack sont toujours identiques à ce calcul.
#include "plugins/common/gles_core/texgen.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using cdp3d::ImageData;

namespace {

constexpr uint32_t kBrushSeed = 0x0CD9;   // graine d'origine des brossages
constexpr int kCell = 128;

bool writePng(const fs::path& file, const ImageData& image) {
    fs::create_directories(file.parent_path());
    return stbi_write_png(file.string().c_str(), image.width, image.height, 4, image.rgba.data(),
                          image.width * 4) != 0;
}

ImageData cell(const ImageData& atlas, int columns, int index) {
    ImageData out;
    out.resize(kCell, kCell);
    const int left = (index % columns) * kCell;
    const int top = (index / columns) * kCell;
    for (int y = 0; y < kCell; ++y) {
        std::copy(atlas.at(left, top + y), atlas.at(left, top + y) + kCell * 4, out.at(0, y));
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage : export_textures <dossier ui/>\n");
        return 2;
    }
    const fs::path ui = argv[1];
    bool ok = true;
    const auto put = [&](const std::string& relative, const ImageData& image) {
        const bool done = writePng(ui / relative, image);
        std::printf("%s %s\n", done ? "écrit" : "ÉCHEC", relative.c_str());
        ok = ok && done;
    };
    for (const int size : {256, 512, 1024}) {
        put("images/textures/brosse_" + std::to_string(size) + ".png",
            cdp3d::brushedMetal(size, false, kBrushSeed));
    }
    for (const int size : {256, 512}) {
        put("images/textures/ronde_" + std::to_string(size) + ".png",
            cdp3d::brushedMetal(size, true, kBrushSeed + 11));
    }
    put("images/effets/matcap.png", cdp3d::matcap(256));
    put("images/effets/ombre.png", cdp3d::blurredRect(false));
    put("images/effets/halo_rect.png", cdp3d::blurredRect(true));
    put("images/effets/halo_rond.png", cdp3d::roundGlow());

    struct Set {
        const char* name;
        int columns;
        int rows;
        ImageData atlas;
    };
    const Set sets[] = {{"cd", cdp3d::kIconColumns, cdp3d::kIconRows, cdp3d::iconAtlas(kCell)},
                        {"usb", cdp3d::kUsbIconColumns, cdp3d::kUsbIconRows, cdp3d::usbIconAtlas(kCell)},
                        {"tuner", cdp3d::kRadioIconColumns, cdp3d::kRadioIconRows,
                         cdp3d::radioIconAtlas(kCell)}};
    std::string json = "{\n";
    for (size_t s = 0; s < 3; ++s) {
        const std::vector<std::string> names = cdp3d::iconSetNames(sets[s].name);
        json += std::string("  \"") + sets[s].name + "\": [\n";
        for (size_t i = 0; i < names.size(); ++i) {
            const std::string file = std::string("images/icones/") + sets[s].name + "_" +
                                     (names[i] == "-" ? "vide" : names[i]) + ".png";
            put(file, cell(sets[s].atlas, sets[s].columns, static_cast<int>(i)));
            json += "    {\"nom\": \"" + names[i] + "\", \"image\": \"" + file + "\"}" +
                    (i + 1 < names.size() ? ",\n" : "\n");
        }
        json += s + 1 < 3 ? "  ],\n" : "  ]\n";
    }
    json += "}\n";
    fs::create_directories(ui / "commun");
    std::ofstream(ui / "commun/icones.json", std::ios::binary) << json;
    return ok ? 0 : 1;
}
