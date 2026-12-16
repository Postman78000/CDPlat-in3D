// Surface de dessin des styles : formes, dégradés, ombres, images, texte et zone modifiée.
// Avec un chemin en argument, écrit une image d'essai (PNG)
#include "../style/surface/text.h"
#include "test_check.h"

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <fstream>
#include <iterator>
#include <string>

using namespace cdpstyle;

namespace {

Color pixel(const Canvas& canvas, int x, int y) {
    const uint8_t* p = canvas.image().at(x, y);
    return {p[0], p[1], p[2], p[3]};
}

const Color kWhite{255, 255, 255, 255};
const Color kBlack{0, 0, 0, 255};

void testShapes() {
    Canvas c;
    c.resize(100, 100);
    c.clear(kWhite);
    CHECK(c.takeDirty() == (IRect{0, 0, 100, 100}));
    CHECK(c.takeDirty().empty());

    c.fill({10, 10, 40, 40}, Paint::solid(kBlack), 20);      // disque
    CHECK(c.takeDirty() == (IRect{10, 10, 40, 40}));
    CHECK(pixel(c, 30, 30).r == 0 && pixel(c, 11, 11).r == 255);
    const int edge = pixel(c, 15, 16).r;
    CHECK(edge > 0 && edge < 255);                           // bord lissé

    c.clear(kWhite);
    c.fill({0, 0, 100, 100}, Paint::linear(180, {{0, kBlack}, {1, kWhite}}));
    CHECK(pixel(c, 50, 0).r < 10 && pixel(c, 50, 99).r > 245 && pixel(c, 0, 50).r == pixel(c, 99, 50).r);

    c.clear(kWhite);
    c.stroke({10, 10, 40, 40}, Paint::solid(kBlack), 2);
    CHECK(pixel(c, 10, 30).r == 0 && pixel(c, 30, 30).r == 255);

    c.clear(kWhite);
    c.shadow({30, 30, 40, 40}, {0, 8, 10, 0, {0, 0, 0, 200}, false});
    CHECK(pixel(c, 50, 50).r == 255 && pixel(c, 50, 74).r < 200 && pixel(c, 50, 2).r == 255);
    c.clear(kWhite);
    c.shadow({30, 30, 40, 40}, {0, 4, 4, 0, {0, 0, 0, 200}, true});
    CHECK(pixel(c, 50, 31).r < 150 && pixel(c, 50, 55).r > 250 && pixel(c, 50, 20).r == 255);

    c.clear(kWhite);
    c.line({10, 50}, {90, 50}, 4, kBlack);
    c.arc({50, 50}, 30, 180, 270, 4, kBlack);
    c.polygon({{5, 80}, {25, 80}, {15, 95}}, Paint::solid(kBlack));
    CHECK(pixel(c, 50, 50).r == 0 && pixel(c, 29, 29).r < 60 && pixel(c, 71, 29).r == 255);
    CHECK(pixel(c, 15, 85).r == 0 && pixel(c, 5, 92).r == 255);

    // Redessin partiel : rien ne change hors de la limite
    c.clear(kWhite);
    c.takeDirty();
    c.setClip({0, 0, 20, 20});
    c.fill({0, 0, 100, 100}, Paint::solid(kBlack));
    CHECK(pixel(c, 10, 10).r == 0 && pixel(c, 30, 30).r == 255);
    CHECK(c.takeDirty() == (IRect{0, 0, 20, 20}));
}

void testImages() {
    Image source;
    source.resize(2, 1);
    source.rgba = {255, 0, 0, 255, 0, 0, 255, 255};
    Canvas c;
    c.resize(20, 20);
    c.draw(source, {0, 0, 20, 10});
    CHECK(pixel(c, 1, 5).r == 255 && pixel(c, 18, 5).b == 255);
    CHECK(pixel(c, 1, 15).a == 0);                           // toile transparente ailleurs
    c.resize(20, 20);
    c.draw(source, {0, 5, 20, 10}, 0, 1.0f, 90);             // le rouge passe en haut
    CHECK(pixel(c, 10, 1).r == 255 && pixel(c, 10, 18).b == 255 && pixel(c, 1, 10).a == 0);
}

void testText(const Font& font) {
    const TextStyle style{&font, 20, 0, kBlack};
    const float one = textWidth(style, "A");
    CHECK(one > 8 && one < 16);
    CHECK(textWidth(style, "é") == one);                     // un caractère, deux octets
    CHECK(textWidth({&font, 20, 3, kBlack}, "AA") == 2 * one + 3);
    const std::string cut = elide(style, "Saturday Night Fever", 100);
    CHECK(cut.size() > 3 && cut.substr(cut.size() - 3) == "…" && textWidth(style, cut) <= 100);
    CHECK(elide(style, "Court", 100) == "Court");

    Canvas c;
    c.resize(200, 40);
    c.clear(kWhite);
    c.takeDirty();
    drawText(c, style, "Essai", {100, 0, 90, 40}, Align::Right);
    const IRect ink = c.takeDirty();
    CHECK(!ink.empty() && ink.x >= 100 && ink.right() <= 191);
    drawText(c, style, "Un texte qui défile longuement", {50, 0, 60, 40}, Align::Left, 25);
    const IRect scrolled = c.takeDirty();
    CHECK(!scrolled.empty() && scrolled.x >= 50 && scrolled.right() <= 110);
}

// Aperçu visuel : une façade dans l'esprit du style Champagne
void sample(const Font& font, const char* path) {
    Canvas c;
    c.resize(640, 320);
    c.fill({0, 0, 640, 320}, Paint::linear(180, {{0, {233, 220, 183, 255}}, {1, {205, 184, 138, 255}}}));
    c.fill({24, 24, 592, 180}, Paint::solid({8, 11, 24, 255}), 20);
    c.shadow({24, 24, 592, 180}, {0, 3, 12, 0, {0, 0, 0, 180}, true}, 20);
    const Color blue{96, 150, 255, 255};
    drawText(c, {&font, 18, 1, blue}, "CD · PLAGE 01/17", {44, 36, 300, 24});
    drawText(c, {&font, 18, 1, blue}, "CD-DA 16/44,1", {296, 36, 300, 24}, Align::Right);
    drawText(c, {&font, 46, 2, {170, 196, 255, 255}}, "Bee Gees", {44, 70, 552, 56}, Align::Center);
    drawText(c, {&font, 24, 0, blue}, "Stayin' Alive — Saturday Night Fever", {44, 128, 552, 30}, Align::Center);
    for (int i = 0; i < 36; ++i) {
        const float h = 8.0f + (i * 37) % 30;
        c.fill({44.0f + i * 15.4f, 192 - h, 11, h}, Paint::solid(blue), 1);
    }
    const char* keys[] = {"ALÉA", "RÉPÉT.", "INTRO", "EQ"};
    for (int i = 0; i < 4; ++i) {
        const Box key{24.0f + i * 112, 232, 100, 54};
        c.shadow(key, {0, 6, 8, 0, {90, 70, 30, 150}, false}, 12);
        c.fill(key, Paint::linear(180, {{0, {246, 235, 206, 255}}, {1, {214, 193, 146, 255}}}), 12);
        c.fill({key.x + 12, key.y + 23, 8, 8}, Paint::solid({112, 88, 40, 255}), 4);
        drawText(c, {&font, 15, 1, {60, 44, 16, 255}}, keys[i], {key.x + 26, key.y, 70, 54});
    }
    const Point knob{560, 262};
    c.fill({knob.x - 40, knob.y - 40, 80, 80}, Paint::radial(0.35f, 0.3f,
           {{0, {250, 244, 226, 255}}, {1, {180, 160, 112, 255}}}), 40);
    c.arc(knob, 46, 135, 300, 4, {40, 90, 220, 255});
    c.line(knob, {knob.x - 20, knob.y - 24}, 4, {50, 36, 12, 255});
    stbi_write_png(path, c.width(), c.height(), 4, c.image().rgba.data(), c.width() * 4);
}

// Les polices livrées avec les styles se chargent et ont les caractères du français
void testStyleFonts(const Font& reference) {
    for (const char* name : {"vt323-400", "ibm-plex-mono-500", "ibm-plex-mono-600"}) {
        std::ifstream in(std::string(CDP_TEST_STYLES) + "/champagne/polices/" + name + ".ttf", std::ios::binary);
        Font font;
        CHECK(font.load({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}));
        for (const char* letter : {"é", "È", "à", "ç", "œ", "…", "—", "·"}) {
            CHECK(font.has(letter));
        }
        CHECK(!font.has("盤"));
    }
    CHECK(reference.has("A"));
}

} // namespace

int main(int argc, char** argv) {
    std::ifstream in(CDP_TEST_FONT, std::ios::binary);
    Font font;
    CHECK(!Font().load({1, 2, 3}));
    CHECK(font.load({std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()}));
    testShapes();
    testImages();
    if (font.valid()) {
        testText(font);
        testStyleFonts(font);
        if (argc > 1) {
            // Second argument : police de l'image d'essai
            Font other;
            if (argc > 2) {
                std::ifstream file(argv[2], std::ios::binary);
                other.load({std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()});
            }
            sample(other.valid() ? other : font, argv[1]);
        }
    }
    return TEST_RESULT();
}
