// Images d'apparence du pack (J3) : chaque texture, icône et police du pack est lue, et les images
// exportées sont identiques au pixel au calcul d'origine (conservé dans texgen.cpp pour l'outil
// export_textures), à chacun des trois niveaux de qualité (EF-TEX-02, EF-TEX-04, EF-TEX-07,
// EF-ICO-03, EF-POL-01, EF-POL-02).
// Exigences couvertes : EF-TEX-01, EF-TEX-03, EF-TEX-05, EF-ICO-01, EF-ICO-02, EF-POL-01, EF-POL-03
#include "test_check.h"

#include "gles_core/quality.h"
#include "gles_core/texgen.h"
#include "gles_core/ui_assets.h"

using namespace cdp3d;

namespace {

constexpr uint32_t kBrushSeed = 0x0CD9;

bool same(const ImageData& a, const ImageData& b) {
    return a.width == b.width && a.height == b.height && a.rgba == b.rgba;
}

void testTextures() {
    std::string error;
    for (const Quality quality : {Quality::Low, Quality::Medium, Quality::High}) {
        const int size = quality == Quality::Low ? 256 : quality == Quality::Medium ? 512 : 1024;
        PackTexture brush, round;
        CHECK(loadPackTexture("brosse", quality, brush, error));
        CHECK(brush.wrap == Wrap::Repeat && brush.mipmaps);
        CHECK(same(brush.image, brushedMetal(size, false, kBrushSeed)));
        CHECK(loadPackTexture("brosse_ronde", quality, round, error));
        CHECK(round.wrap == Wrap::Clamp);
        CHECK(same(round.image, brushedMetal(std::min(size, 512), true, kBrushSeed + 11)));
    }
    PackTexture texture;
    CHECK(loadPackTexture("matcap", Quality::High, texture, error) && same(texture.image, matcap(256)));
    CHECK(loadPackTexture("ombre", Quality::Low, texture, error) && same(texture.image, blurredRect(false)));
    CHECK(loadPackTexture("halo_rect", Quality::Low, texture, error) && same(texture.image, blurredRect(true)));
    CHECK(loadPackTexture("halo_rond", Quality::Low, texture, error) && same(texture.image, roundGlow()));
    CHECK(!loadPackTexture("inconnue", Quality::Low, texture, error) && !error.empty());
}

void testIcons() {
    std::string error;
    struct Set {
        const char* name;
        int columns;
        int rows;
        ImageData expected;
    };
    const Set sets[] = {{"cd", kIconColumns, kIconRows, iconAtlas(128)},
                        {"usb", kUsbIconColumns, kUsbIconRows, usbIconAtlas(128)},
                        {"tuner", kRadioIconColumns, kRadioIconRows, radioIconAtlas(128)}};
    for (const Set& set : sets) {
        const ImageData atlas = loadIconAtlas(set.name, set.columns, set.rows, error);
        CHECK(same(atlas, set.expected));
        const std::vector<std::string> names = iconSetNames(set.name);
        for (size_t i = 0; i < names.size(); ++i) {
            CHECK(packIconIndex(set.name, names[i]) == static_cast<int>(i));
        }
    }
    CHECK(iconIndex("play") == 0 && usbIconIndex("source") == 4 && radioIconIndex("globe") == 0);
    CHECK(iconIndex("inconnu") == -1);
    CHECK(loadIconAtlas("absent", 4, 3, error).width == 0 && !error.empty());
}

void testFonts() {
    std::vector<unsigned char> data;
    std::string error;
    CHECK(loadPackFont("fenetre", data, error) && data.size() > 100000);
    CHECK(!loadPackFont("inconnue", data, error));
    // Police matricielle : « A » et la case vide
    const uint8_t a[7] = {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11};
    const uint8_t* glyph = matrixGlyph('A');
    for (int row = 0; row < 7; ++row) {
        CHECK(glyph[row] == a[row]);
    }
    int lit = 0;
    for (int code = 0x20; code <= 0x7e; ++code) {
        for (int row = 0; row < 7; ++row) {
            lit += matrixGlyph(static_cast<unsigned char>(code))[row] != 0;
        }
    }
    CHECK(lit > 300);
    for (int row = 0; row < 7; ++row) {
        CHECK(matrixGlyph(' ')[row] == 0 && matrixGlyph(0x01)[row] == 0);   // hors table : espace
    }
}

} // namespace

int main() {
    testTextures();
    testIcons();
    testFonts();
    return TEST_RESULT();
}
