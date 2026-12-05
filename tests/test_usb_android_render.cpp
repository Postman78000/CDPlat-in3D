// Rendu du lecteur USB aux formats Android, portrait (460 x 1000) et large (844 x 390), comparé à des
// images de référence : afficheur riche, liste À SUIVRE, curseur de volume horizontal. Ignoré (code
// 77) sans contexte OpenGL ES 2.0.
//   test_usb_android_render [--output dossier] [--update]
// Exigences couvertes : EF-AND-30, EF-AND-69
#include "test_check.h"
#include "gles_core/ui_settings.h"
#include "render_compare.h"

#include "render/usb_scene.h"
#include "usb/surface/key_sequence.h"
#include "usb/surface/usb_layout.h"

#include <cmath>
#include <cstdio>

using namespace cdp3d;
using cdpusb::Screen;
using cdpusb::UsbView;

namespace {

constexpr int kSkip = 77;

// Pochette d'essai : dégradé et damier, pour voir son cadrage
std::shared_ptr<const cdpusb::CoverImage> sampleCover() {
    auto cover = std::make_shared<cdpusb::CoverImage>();
    cover->width = 256;
    cover->height = 256;
    cover->rgba.resize(256 * 256 * 4);
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            uint8_t* p = &cover->rgba[(static_cast<size_t>(y) * 256 + x) * 4];
            const bool check = ((x / 32) + (y / 32)) % 2 == 0;
            p[0] = static_cast<uint8_t>(check ? 200 : 40 + x / 3);
            p[1] = static_cast<uint8_t>(60 + y / 2);
            p[2] = static_cast<uint8_t>(check ? 90 : 160);
            p[3] = 255;
        }
    }
    return cover;
}

UsbView base() {
    UsbView v;
    v.power = true;
    v.hasKey = true;
    v.keyName = "MUSIQUE-NAS";
    v.keyKind = cdpusb::UsbKey::Kind::Network;
    v.led = cdpusb::LedState::Steady;
    v.trackCount = 1284;
    v.albumCount = 96;
    v.totalSeconds = 21 * 3600 + 14 * 60;
    v.scopeArtist = "MUSIQUE-NAS";
    v.volume = 62;
    for (const char* name : {"previous", "play", "next", "stop", "source", "power", "shuffle",
                             "repeat", "navigate", "switch:radio", "switch:cd", "mute"}) {
        v.buttons[name].enabled = true;
    }
    v.buttons["bluetooth"].enabled = false;
    v.buttons["power"].on = true;
    v.screen = Screen::Stopped;
    return v;
}

UsbView playing() {
    UsbView v = base();
    v.artist = "Bee Gees";
    v.title = "Stayin' Alive";
    v.album = "The Very Best Of";
    v.format = "FLAC 16/44.1";
    v.number = 1;
    v.total = 14;
    v.position = 76;
    v.duration = 365;
    v.upcoming = {{2, "Night Fever", 213}, {3, "Jive Talkin'", 224}, {4, "Tragedy", 303},
                  {5, "Too Much Heaven", 295}, {6, "How Deep Is Your Love", 245}};
    v.volume = 18;
    v.buttons["source"].on = true;
    v.screen = Screen::Playing;
    v.shuffle = 0;
    v.repeat = 0;
    v.replayGain = "AUTO";
    v.buttons["play"].on = true;
    v.cover = sampleCover();
    v.coverRevision = 1;
    for (int i = 0; i < 32; ++i) {
        v.spectrum.push_back(2 + static_cast<int>(8 * std::abs(std::sin(i * 0.37))));
    }
    return v;
}

} // namespace

int main(int argc, char* argv[]) {
    RenderOptions run = parseRenderOptions(argc, argv, CDP_TEST_REFERENCES);
    std::string error;
    struct Shape {
        const char* name;
        const std::string& json;
        SceneFormat format;
    };
    const Shape shapes[] = {{"portrait", usbsurf::builtInPortraitLayoutJson(), kPortraitFormat},
                            {"wide", usbsurf::builtInWideLayoutJson(), kWideFormat}};
    for (const Shape& shape : shapes) {
        GlWindow window;
        WindowOptions options;
        options.hidden = true;
        options.width = static_cast<int>(shape.format.width);
        options.height = static_cast<int>(shape.format.height);
        options.samples = 4;
        if (!window.create(options, error)) {
            std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
            GlWindow::quit();
            return kSkip;
        }
        window.setVsync(false);
        prepareComparison(run, window);

        struct Scene {
            std::string name;
            UsbView view;
        };
        std::vector<Scene> scenes;
        {
            UsbView v = base();
            v.power = false;
            v.screen = Screen::Standby;
            v.led = cdpusb::LedState::Off;
            v.buttons["power"].on = false;
            scenes.push_back({"veille", v});
        }
        scenes.push_back({"arret", base()});
        scenes.push_back({"lecture", playing()});
        {
            UsbView v = playing();
            v.shuffle = 1;
            v.buttons["shuffle"].on = true;
            v.paused = true;
            v.buttons["play"].on = false;
            v.cover = nullptr;
            v.coverRevision = 2;
            scenes.push_back({"pause_sans_pochette", v});
        }
        {
            UsbView v = base();
            v.screen = Screen::Navigation;
            v.navLevel = "ARTISTES";
            v.navEntries = {"Art Blakey", "Bill Evans", "Charles Mingus", "Chet Baker", "Dave Brubeck"};
            v.navSelected = 0;
            v.navPosition = 3;
            v.navCount = 48;
            v.buttons["navigate"].on = true;
            scenes.push_back({"navigation", v});
        }

        usbsurf::FacadeLayout layout;
        CHECK(usbsurf::parseFacadeLayout(shape.json, layout, error));
        layout.removeCommands({"switch:cd", "bluetooth"});
        const Camera camera(packCamera(), layout.format);
        int w = 0, h = 0;
        window.pixelSize(w, h);
        const Viewport viewport = Viewport::fit(w, h, layout.format);
        usbsurf::KeySequence sequence;
        sequence.configure(layout.sequence);
        usb3d::UsbStyle style;
        CHECK(parseFinish("champagne", style.finish));
        style.textureDir = CDP_TEST_TEXTURES;
        usb3d::UsbRenderer renderer(layout, style);
        if (!renderer.create(Quality::High, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        for (const Scene& scene : scenes) {
            renderer.setKey(sequence.restPose(false), scene.view.keyName);
            renderer.render(scene.view, camera, viewport, 100000);
            renderer.render(scene.view, camera, viewport, 101000);
            const ImageData full = grab(window);
            CHECK(renderer.stats().drawCalls <= 400);
            check(run, std::string("usb_") + shape.name + "_" + scene.name, full);
        }
        renderer.destroy();
        window.destroy();
    }
    GlWindow::quit();
    return TEST_RESULT();
}
