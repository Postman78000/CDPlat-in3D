// Port C++ de lcd-matrix.js : les valeurs attendues viennent des formules JS
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/surface.h"
#include "../plugins/player_champagne_gles/core/view_state.h"

using namespace cdp3d;

namespace {

int litPixels(const Surface& s, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const Rgba p = s.pixel(x, y);
            count += (p.a > 128 && (p.r || p.g || p.b)) ? 1 : 0;
        }
    }
    return count;
}

} // namespace

int main() {
    const lcd::Config cfg;
    // dotSize 2 -> round(3) = 3 ; dotGap 1 -> round(1,5) = 2
    CHECK(lcd::scaledDotSize(cfg) == 3 && lcd::scaledDotGap(cfg) == 2);
    CHECK(lcd::glyphWidth(cfg) == 23 && lcd::glyphHeight(cfg) == 33);
    CHECK(lcd::textWidth("", cfg) == 0);
    // textWidth de lcd-matrix.js : n x (23 + 5) - 5, avec 5 = charGap + point
    CHECK(lcd::textWidth("AB", cfg) == 51);

    // Largeur 609 : zone de 487 à partir de 61
    CHECK(lcd::scrollX("AB", 609, 0, true, cfg) == 548);
    CHECK(lcd::scrollX("AB", 609, 10, true, cfg) == 528);
    CHECK(lcd::scrollX("AB", 609, 269, true, cfg) == 548);   // période 538 : 269 x 2
    CHECK(lcd::scrollX("AB", 609, 0, false, cfg) == 279);

    lcd::Config bluetooth;
    bluetooth.dotSize = 2;
    bluetooth.dotGap = 1;
    CHECK(lcd::glyphWidth(bluetooth) == 23);

    // 'I' (colonnes centrales) dessiné à une position connue
    Surface surface;
    surface.reset(100, 50, 1);
    lcd::Config plain;
    plain.drawSeparators = false;
    plain.dotRounding = 0;
    lcd::drawText(surface, "I", 10, 5, plain);
    // Police 5x7 : 'I' = 0x0E, 0x04 x 5, 0x0E -> 11 points de 3x3
    CHECK(litPixels(surface, 0, 0, 100, 50) == 11 * 9);
    // Première rangée : colonnes 1 à 3
    CHECK(surface.pixel(15, 5).a == 255 && surface.pixel(10, 5).a == 0);
    CHECK(surface.pixel(15, 5).b == 255 && surface.pixel(15, 5).r == 60);

    // Réglage par défaut : rien que les points allumés, aucune colonne parasite
    Surface text;
    text.reset(100, 50, 1);
    lcd::drawText(text, "II", 10, 5, lcd::Config());
    int dark = 0;
    for (int y = 0; y < text.height(); ++y) {
        for (int x = 0; x < text.width(); ++x) {
            const Rgba p = text.pixel(x, y);
            dark += (p.a > 0 && !p.r && !p.g && !p.b) ? 1 : 0;
        }
    }
    CHECK(dark == 0);

    // Résolution double : même dessin, deux fois plus grand
    Surface fine;
    fine.reset(100, 50, 2);
    lcd::drawText(fine, "I", 10, 5, plain);
    CHECK(fine.width() == 200 && fine.height() == 100);
    CHECK(litPixels(fine, 0, 0, 200, 100) == 11 * 36);

    // Caractères hors police : la place est réservée, rien n'est dessiné
    surface.clear();
    lcd::drawText(surface, "\x01\xE9", 0, 0, plain);
    CHECK(litPixels(surface, 0, 0, 100, 50) == 0);

    // Icône de liaison des appareils connectés, en vert
    Surface line;
    line.reset(600, 48, 1);
    lcd::renderLine(line, "A", true, plain);
    bool green = false;
    for (int x = 6; x < 40; ++x) {
        for (int y = 0; y < 48; ++y) {
            const Rgba p = line.pixel(x, y);
            green = green || (p.a == 255 && p.g == 255 && p.r == 60 && p.b == 60);
        }
    }
    CHECK(green);

    // Sélection au centre de la liste, comme en 2D
    CHECK(firstVisibleItem(4, 0, 5) == -2);
    CHECK(firstVisibleItem(4, 3, 5) == 1);
    CHECK(firstVisibleItem(20, 10, 5) == 8);

    // Police TrueType absente : aucun dessin, aucun plantage
    TrueTypeFont font;
    CHECK(font.textWidth("abc", 18) == 0);
    surface.clear();
    font.draw(surface, "abc", 0, 10, 18, Rgba{});
    CHECK(litPixels(surface, 0, 0, 100, 50) == 0);
    return TEST_RESULT();
}
