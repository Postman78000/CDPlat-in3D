// Sortie directe (Linux) : traduction des entrées et écriture sur un framebuffer d'essai
#include "style/sortie/framebuffer.h"
#include "test_check.h"

#include <linux/input.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>

using namespace cdpstyle;

namespace {

void testTouch() {
    InputDecoder decoder(1024, 600, true);
    InputDevice d;
    d.touch = true;
    d.maxX = d.maxY = 4096;
    std::vector<Input> out;
    decoder.event(d, EV_ABS, ABS_MT_TRACKING_ID, 1, out);
    decoder.event(d, EV_ABS, ABS_MT_POSITION_X, 2048, out);
    decoder.event(d, EV_ABS, ABS_MT_POSITION_Y, 1024, out);
    decoder.event(d, EV_SYN, SYN_REPORT, 0, out);
    CHECK(out.size() == 1 && out[0].type == Input::Type::Down && out[0].x == 512 && out[0].y == 150);
    // Un deuxième doigt ne déplace pas le contact
    decoder.event(d, EV_ABS, ABS_MT_SLOT, 1, out);
    decoder.event(d, EV_ABS, ABS_MT_POSITION_X, 0, out);
    decoder.event(d, EV_SYN, SYN_REPORT, 0, out);
    CHECK(out.size() == 1);
    decoder.event(d, EV_ABS, ABS_MT_SLOT, 0, out);
    decoder.event(d, EV_ABS, ABS_MT_TRACKING_ID, -1, out);
    decoder.event(d, EV_SYN, SYN_REPORT, 0, out);
    CHECK(out.size() == 2 && out[1].type == Input::Type::Up && out[1].x == 512);
}

void testMouseAndKeys() {
    InputDecoder decoder(1024, 600, true);
    InputDevice d;
    d.mouse = true;
    std::vector<Input> out;
    decoder.event(d, EV_REL, REL_X, 5000, out);             // bornée à l'écran
    decoder.event(d, EV_KEY, BTN_LEFT, 1, out);
    decoder.event(d, EV_SYN, SYN_REPORT, 0, out);
    CHECK(out.size() == 1 && out[0].type == Input::Type::Down && out[0].x == 1023 && out[0].y == 300);
    out.clear();
    decoder.event(d, EV_REL, REL_WHEEL, -1, out);
    CHECK(out.size() == 1 && out[0].type == Input::Type::Wheel && out[0].step == -1);

    const auto name = [&](int code) {
        out.clear();
        decoder.event(d, EV_KEY, code, 1, out);
        decoder.event(d, EV_KEY, code, 0, out);
        return out.size() == 1 ? out[0].key : std::string();
    };
    CHECK(name(KEY_Q) == "a" && name(KEY_A) == "q" && name(KEY_SEMICOLON) == "m" && name(KEY_W) == "z");
    CHECK(name(KEY_1) == "1" && name(KEY_KP0) == "0" && name(KEY_ENTER) == "Enter");
    CHECK(name(KEY_OK) == "Enter" && name(KEY_PLAYPAUSE) == "MediaPlayPause" && name(KEY_BACK) == "Escape");
    decoder.event(d, EV_KEY, KEY_LEFTCTRL, 1, out);
    out.clear();
    decoder.event(d, EV_KEY, KEY_A, 1, out);
    CHECK(out.size() == 1 && out[0].ctrl && out[0].key == "q");

    InputDecoder qwerty(1024, 600, false);
    out.clear();
    qwerty.event(d, EV_KEY, KEY_Q, 1, out);
    CHECK(out.size() == 1 && out[0].key == "q");
}

void testScreen() {
    const auto file = std::filesystem::temp_directory_path() / "cdp_test_fb";
    std::ofstream(file, std::ios::binary).close();
    for (const int bits : {16, 32}) {
        setenv("CDPLAT_IN3D_FB_GEOMETRY", ("64x32x" + std::to_string(bits)).c_str(), 1);
        Framebuffer screen;
        std::string error;
        CHECK(screen.open(file.string(), true, error));
        CHECK(screen.width() == 64 && screen.height() == 32);
        Canvas canvas;
        canvas.resize(64, 32);
        canvas.fill({0, 0, 64, 32}, Paint::solid({255, 0, 0, 255}));
        screen.present(canvas, {{0, 0, 8, 8}});          // une seule zone est écrite
        std::ifstream in(file, std::ios::binary);
        const std::string data{std::istreambuf_iterator<char>(in), {}};
        const size_t bytes = static_cast<size_t>(bits / 8);
        CHECK(data.size() == 64 * 32 * bytes);
        const std::string red = bits == 16 ? std::string("\x00\xf8", 2) : std::string("\x00\x00\xff\x00", 4);
        CHECK(data.compare(0, bytes, red) == 0);
        CHECK(data.compare(8 * bytes, bytes, std::string(bytes, '\0')) == 0);
    }
    unsetenv("CDPLAT_IN3D_FB_GEOMETRY");
    Framebuffer screen;
    std::string error;
    CHECK(!screen.open(file.string(), true, error) && !error.empty());  // fichier sans géométrie : refusé
    std::filesystem::remove(file);
}

// Écran tourné : image de 32 × 64 sur une dalle de 64 × 32, toucher et pixels à la même place
void testRotation() {
    for (const int degrees : {90, 180, 270}) {
        InputDecoder decoder(64, 32, false);
        decoder.rotate(degrees);
        InputDevice panel;
        panel.touch = true;
        panel.maxX = 64;
        panel.maxY = 32;
        std::vector<Input> out;
        decoder.event(panel, EV_ABS, ABS_X, 48, out);
        decoder.event(panel, EV_ABS, ABS_Y, 8, out);
        decoder.event(panel, EV_KEY, BTN_TOUCH, 1, out);
        decoder.event(panel, EV_SYN, SYN_REPORT, 0, out);
        CHECK(out.size() == 1);
        CHECK(out[0].x == (degrees == 90 ? 8 : degrees == 180 ? 16 : 24));
        CHECK(out[0].y == (degrees == 90 ? 16 : degrees == 180 ? 24 : 48));

        const auto file = std::filesystem::temp_directory_path() / "cdp_test_fb_rot";
        std::ofstream(file, std::ios::binary).close();
        setenv("CDPLAT_IN3D_FB_GEOMETRY", "64x32x16", 1);
        {
            Framebuffer screen;
            std::string error;
            CHECK(screen.open(file.string(), true, error));
            screen.rotate(degrees);
            const bool turned = degrees != 180;
            CHECK(screen.width() == (turned ? 32 : 64) && screen.height() == (turned ? 64 : 32));
            CHECK(screen.rotation() == degrees);
            Canvas canvas;
            canvas.resize(screen.width(), screen.height());
            canvas.fill({0, 0, 1, 1}, Paint::solid({255, 0, 0, 255}));      // le coin en haut à gauche
            screen.present(canvas, {canvas.bounds()});
        }
        std::ifstream in(file, std::ios::binary);
        const std::string data{std::istreambuf_iterator<char>(in), {}};
        // En haut à droite, en bas à droite, en bas à gauche
        const size_t corner = degrees == 90 ? 63 : degrees == 180 ? 31 * 64 + 63 : 31 * 64;
        CHECK(data.compare(corner * 2, 2, std::string("\x00\xf8", 2)) == 0);
        unsetenv("CDPLAT_IN3D_FB_GEOMETRY");
        std::filesystem::remove(file);
    }
}

} // namespace

int main() {
    testRotation();
    testTouch();
    testMouseAndKeys();
    testScreen();
    return TEST_RESULT();
}
