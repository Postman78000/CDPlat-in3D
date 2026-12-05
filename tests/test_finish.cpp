// Finitions de la façade : choix et chargement des textures
#include "test_check.h"

#include "../plugins/common/gles_core/finish.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace cdp3d;

namespace {

void writeText(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary) << text;
}

bool close(float value, int expected, float tolerance) {
    return std::abs(value * 255.0f - static_cast<float>(expected)) <= tolerance;
}

} // namespace

int main() {
    Finish finish = Finish::Champagne;
    CHECK(parseFinish("noir", finish) && finish == Finish::Black);
    CHECK(parseFinish(" Argent\r\n", finish) && finish == Finish::Silver);
    CHECK(parseFinish("argente", finish) && finish == Finish::Silver);
    CHECK(parseFinish("Acajou", finish) && finish == Finish::Mahogany);
    CHECK(parseFinish("anthracite", finish) && finish == Finish::Black);
    CHECK(parseFinish("CHAMPAGNE", finish) && finish == Finish::Champagne);
    CHECK(!parseFinish("dore", finish) && !parseFinish("", finish) &&
          !parseFinish("noir2", finish));
    CHECK(finish == Finish::Champagne);

    // Priorité : option, puis fichier d'installation, puis champagne
    const fs::path root = fs::temp_directory_path() / "cdp_test_finish";
    fs::remove_all(root);
    fs::create_directories(root);
    const fs::path installed = root / "finition.txt";
    CHECK(resolveFinish("", installed) == Finish::Champagne);        // fichier absent
    writeText(installed, "noir\r\n");
    CHECK(resolveFinish("", installed) == Finish::Black);
    CHECK(resolveFinish("argent", installed) == Finish::Silver);
    CHECK(resolveFinish("champagne", installed) == Finish::Champagne);
    CHECK(resolveFinish("inconnue", installed) == Finish::Black);
    writeText(installed, "\xEF\xBB\xBF" "argent");
    CHECK(resolveFinish("", installed) == Finish::Silver);
    writeText(installed, "rose");
    CHECK(resolveFinish("", installed) == Finish::Champagne);
    writeText(installed, "");
    CHECK(resolveFinish("", installed) == Finish::Champagne);

    // Textures du dépôt : couleur et rugosité annoncées par brushed_metal.py
    struct Expected {
        Finish finish;
        int r, g, b, roughness;
    };
    const Expected table[] = {{Finish::Champagne, 196, 176, 140, 87},
                              {Finish::Silver, 178, 180, 183, 82},
                              {Finish::Black, 28, 28, 30, 107},
                              {Finish::Mahogany, 104, 44, 30, 122}};
    for (const Expected& e : table) {
        FinishTextures textures;
        std::string error;
        CHECK(loadFinishTextures(CDP_TEST_TEXTURE_DIR, e.finish, 512, true, textures, error));
        CHECK(textures.surface.width == 512 && textures.surface.height == 512);
        CHECK(textures.normals.width == 512);
        CHECK(close(textures.average.r, e.r, 4) && close(textures.average.g, e.g, 4) &&
              close(textures.average.b, e.b, 4));
        double roughness = 0, up = 0;
        for (size_t i = 0; i < textures.surface.rgba.size(); i += 4) {
            roughness += textures.surface.rgba[i + 3];
        }
        for (size_t i = 0; i < textures.normals.rgba.size(); i += 4) {
            up += textures.normals.rgba[i + 2];
        }
        const double pixels = 512.0 * 512.0;
        std::printf("%s : couleur %.0f %.0f %.0f, rugosite %.1f\n", finishName(e.finish),
                    textures.average.r * 255, textures.average.g * 255,
                    textures.average.b * 255, roughness / pixels);
        CHECK(std::abs(roughness / pixels - e.roughness) < 5);
        CHECK(up / pixels > 220);   // normales proches de la face
        CHECK(finishStyle(e.finish).base.r * 255 > e.r - 1);
    }

    // Sans normales (qualité basse), ou textures absentes ou abîmées
    FinishTextures textures;
    std::string error;
    CHECK(loadFinishTextures(CDP_TEST_TEXTURE_DIR, Finish::Black, 2048, false, textures, error));
    CHECK(textures.surface.width == 2048 && textures.normals.width == 0);
    CHECK(!loadFinishTextures(root, Finish::Black, 512, true, textures, error));
    CHECK(!error.empty() && textures.surface.width == 2048);   // inchangé
    writeText(root / "metal_brosse_noir_2048.png", "pas une image");
    CHECK(!loadFinishTextures(root, Finish::Black, 512, true, textures, error));

    fs::remove_all(root);
    return TEST_RESULT();
}
