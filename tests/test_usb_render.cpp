// Rendu de la façade du lecteur USB : chaque écran principal, comparé à des images de
// référence.
//   test_usb_render [--output dossier] [--update]
// Une image sans référence est signalée sans échec. Code 77 : aucun contexte OpenGL ES 2.0
// (test ignoré). Exigences couvertes : EF-UI-01 à 04, EF-ANI-01, 02, EF-VOL-01, EF-VOL-05,
// EF-CAR-02
#include "test_check.h"
#include "render_compare.h"

#include "render/usb_scene.h"
#include "usb/surface/key_sequence.h"
#include "usb/surface/usb_carousel.h"
#include "usb/surface/usb_layout.h"

#include <cmath>
#include <cstdio>

using namespace cdp3d;
using cdpusb::Screen;
using cdpusb::UsbView;

namespace {

constexpr int kSkip = 77;
const char* const kFinishes[] = {"champagne", "argent", "noir"};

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
    options.width = 1024;
    options.height = 600;
    options.samples = 4;
    std::string error;
    if (!window.create(options, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    window.setVsync(false);
    prepareComparison(run, window);
    const Camera camera;
    const Viewport viewport = Viewport::fit(1024, 600);

    usbsurf::FacadeLayout layout;
    CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInLayoutJson(), layout, error));

    // Écrans, en finition champagne ; la lecture dans les trois finitions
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
        for (auto& [name, b] : v.buttons) {
            b.enabled = name == "power";
        }
        scenes.push_back({"veille", v});
    }
    {
        UsbView v = base();
        v.hasKey = false;
        v.screen = Screen::NoKey;
        v.led = cdpusb::LedState::Off;
        scenes.push_back({"sans_cle", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::Scanning;
        v.scanning = true;
        v.led = cdpusb::LedState::Blink;
        v.trackCount = 412;
        v.albumCount = 31;
        scenes.push_back({"scan", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::Resume;
        v.resumeTitle = "Blue in Green";
        v.resumePosition = 154;
        scenes.push_back({"reprise", v});
    }
    scenes.push_back({"arret", base()});
    scenes.push_back({"lecture", playing()});
    {
        UsbView v = playing();
        v.paused = true;
        v.buttons["play"].on = false;
        scenes.push_back({"pause", v});
    }
    {
        UsbView v = playing();
        v.volumeShown = true;
        v.volume = 42;
        scenes.push_back({"volume", v});
    }
    {
        UsbView v = playing();
        v.muted = true;
        v.volumeShown = true;
        v.buttons["mute"].on = true;
        scenes.push_back({"muet", v});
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
    {
        UsbView v = base();
        v.screen = Screen::SourceSelect;
        v.sources = {{"MA CLE USB", cdpusb::UsbKey::Kind::Physical, true, false},
                     {"MUSIQUE-NAS", cdpusb::UsbKey::Kind::Network, false, false},
                     {"+ AJOUTER UN DOSSIER...", cdpusb::UsbKey::Kind::LocalFolder, true, true}};
        v.sourceSelected = 1;
        scenes.push_back({"source", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::Error;
        v.errorTitle = "RESEAU INDISPONIBLE";
        v.errorDetail = "LECTURE POUR REPRENDRE";
        v.led = cdpusb::LedState::Error;
        scenes.push_back({"erreur", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::SourceMenu;
        v.menuKeyName = "MUSIQUE-NAS";
        v.menuEntries = {"RENOMMER", "RETIRER"};
        v.menuSelected = 0;
        scenes.push_back({"cle_menu", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::Rename;
        v.renameText = "Salon - NAS";
        scenes.push_back({"cle_renommer", v});
    }
    {
        UsbView v = base();
        v.screen = Screen::DecoderHelp;
        v.helpLines = {"DECODEUR AAC ABSENT",
                       "Installez une version complete de FFmpeg",
                       "(bibliotheques partagees) et indiquez",
                       "son dossier dans webradio.conf",
                       "(ffmpeg_aac_dossier).",
                       "Ces bibliotheques sont soumises a licence ;",
                       "leur installation releve de l'utilisateur."};
        scenes.push_back({"popup_aac", v});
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
    {
        UsbView v = playing();
        v.buttons["next"].pressed = true;
        scenes.push_back({"touche_enfoncee", v});
    }
    {
        // Carrousel des pochettes (issue #25) : une pochette connue au centre, le CD vierge ailleurs
        UsbView v = base();
        v.screen = Screen::Carousel;
        v.carousel.open = true;
        v.carousel.position = 2;
        v.carousel.count = 9;
        const char* const artists[] = {"Art Blakey", "Bill Evans", "Miles Davis", "Chet Baker", "Dave Brubeck",
                                       "Charles Mingus", "John Coltrane"};
        const char* const albums[] = {"Moanin'", "Waltz for Debby", "Kind of Blue", "Chet Baker Sings",
                                      "Time Out", "Mingus Ah Um", "A Love Supreme, Live at the Village Vanguard"};
        for (int offset = -2; offset <= 4; ++offset) {
            cdpusb::CarouselItemView item;
            item.offset = offset;
            item.albumKey = std::string("album-") + std::to_string(offset + 2);
            item.artist = artists[offset + 2];
            item.album = albums[offset + 2];
            if (offset == 0 || offset == 2) {
                item.art = sampleCover();
                item.artRevision = static_cast<uint64_t>(offset + 10);
            }
            v.carousel.items.push_back(item);
        }
        scenes.push_back({"carrousel", v});
    }

    usbsurf::KeySequence sequence;
    sequence.configure(layout.sequence);
    for (int finish = 0; finish < 3; ++finish) {
        usb3d::UsbStyle style;
        CHECK(parseFinish(kFinishes[finish], style.finish));
        style.textureDir = CDP_TEST_TEXTURES;
        usb3d::UsbRenderer renderer(layout, style);
        if (!renderer.create(Quality::High, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        for (const Scene& scene : scenes) {
            // Champagne : tous les écrans ; autres finitions : la lecture seulement
            if (finish > 0 && scene.name != "lecture") {
                continue;
            }
            // Clé en place, en saillie du port, quand l'écran en suppose une
            renderer.setKey(sequence.restPose(scene.view.hasKey), scene.view.keyName);
            // Deux images : les animations atteignent leur état final
            // Le carrousel est une surcouche sur toute la fenêtre (issue #28)
            const usbsurf::Rect area = usbsurf::visibleArea(viewport.scale, viewport.offsetX, viewport.offsetY,
                                                            1024, 600);
            renderer.render(scene.view, camera, viewport, 100000);
            renderer.drawOverlay(scene.view, area, 1024, 600, 100000);
            renderer.render(scene.view, camera, viewport, 101000);
            renderer.drawOverlay(scene.view, area, 1024, 600, 101000);
            const ImageData full = grab(window);
            CHECK(renderer.stats().drawCalls <= 300);
            size_t visible = 0;
            for (size_t i = 0; i < full.rgba.size(); i += 4) {
                visible += full.rgba[i] + full.rgba[i + 1] + full.rgba[i + 2] > 30 ? 1 : 0;
            }
            CHECK(visible > full.rgba.size() / 4 / 3);   // la façade est visible, même en veille
            check(run, "usb_" + scene.name + "_" + kFinishes[finish], full);
        }
    }
    GlWindow::quit();
    return TEST_RESULT();
}
