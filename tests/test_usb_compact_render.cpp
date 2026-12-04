// Rendu du lecteur USB en format compact (1920 x 300), main droite puis main gauche, comparé à des
// images de référence. Ignoré (code 77) sans contexte OpenGL ES 2.0.
//   test_usb_compact_render [--output dossier] [--update]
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
    v.screen = Screen::Playing;
    v.number = 3;
    v.total = 12;
    v.position = 154;
    v.duration = 482;
    v.artist = "Miles Davis";
    v.title = "Freddie Freeloader";
    v.album = "Kind of Blue";
    v.format = "FLAC 24/96";
    v.shuffle = 1;
    v.repeat = 2;
    v.replayGain = "ALBUM";
    v.buttons["play"].on = true;
    v.buttons["shuffle"].on = true;
    v.buttons["repeat"].on = true;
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
    GlWindow window;
    WindowOptions options;
    options.hidden = true;
    options.width = 1920;
    options.height = 300;
    options.samples = 4;
    std::string error;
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
    scenes.push_back({"cle_en_place", playing()});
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
    {
        UsbView v = base();
        v.screen = Screen::DecoderHelp;
        v.helpNotice = true;
        v.helpLines = {"POCHETTES EN LIGNE", "Une adresse e-mail est demandee par",
                       "MusicBrainz. Renseignez \"contact\"", "dans usb.json (dossier des reglages),",
                       "ou relancez l'installation."};
        scenes.push_back({"popup_contact", v});
    }

    for (const bool left : {false, true}) {
        usbsurf::FacadeLayout layout;
        CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInCompactLayoutJson(), layout, error));
        if (left) {
            usbsurf::swapBlocks(layout);
        }
        const Camera camera(packCamera(), layout.format);
        int w = 0, h = 0;
        window.pixelSize(w, h);
        CHECK(w == 1920 && h == 300);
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
            // Clé masquée, sauf pour l'image qui la montre : avec la caméra d'un appareil seul (300
            // unités de haut), la saillie de la clé masquerait la plaque
            const bool showKey = scene.name == "cle_en_place";
            renderer.setKey(sequence.restPose(showKey), scene.view.keyName);
            renderer.render(scene.view, camera, viewport, 100000);
            renderer.render(scene.view, camera, viewport, 101000);
            const ImageData full = grab(window);
            CHECK(renderer.stats().drawCalls <= 300);
            check(run, "usb_compact_" + scene.name + (left ? "_gauche" : "_droite"), full);
        }
    }
    GlWindow::quit();
    return TEST_RESULT();
}
