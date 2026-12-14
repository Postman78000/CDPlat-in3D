// Carrousel des pochettes sur toute la fenêtre (issue #28) : rendu dans des fenêtres de formes
// différentes, façade comprise (paysage, portrait, fenêtre large, bande compacte de la pile dans une
// fenêtre 16:9), comparé à des images de référence quand elles existent. Vérifie que le fond couvre
// la fenêtre entière (même hors de la scène), que la pochette centrale est au centre du dessin et
// que ses contacts tombent là où elle est dessinée. Ignoré (code 77) sans contexte OpenGL ES 2.0.
//   test_usb_carousel_window [--output dossier] [--update]
// Exigences couvertes : EF-CAR-02, EF-CAR-07
#include "test_check.h"
#include "gles_core/ui_settings.h"
#include "render_compare.h"

#include "render/usb_scene.h"
#include "usb/surface/usb_carousel.h"
#include "usb/surface/usb_layout.h"
#include "usb/surface/usb_style.h"

#include <cmath>
#include <cstdio>

using namespace cdp3d;
using cdpusb::Screen;
using cdpusb::UsbView;

namespace {

constexpr int kSkip = 77;

// Pochette d'essai : damier en dégradé, pour voir son cadrage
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

UsbView carouselView() {
    UsbView v;
    v.power = true;
    v.hasKey = true;
    v.keyName = "MUSIQUE-NAS";
    v.keyKind = cdpusb::UsbKey::Kind::Network;
    v.led = cdpusb::LedState::Steady;
    v.volume = 62;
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
    return v;
}

struct Shape {
    const char* name;
    const std::string& layout;
    int width;
    int height;
};

int channelSum(const ImageData& image, int x, int y) {
    const uint8_t* p = image.at(x, y);
    return p[0] + p[1] + p[2];
}

} // namespace

int main(int argc, char* argv[]) {
    RenderOptions run = parseRenderOptions(argc, argv, CDP_TEST_REFERENCES);
    const Shape shapes[] = {
        {"paysage", usbsurf::builtInLayoutJson(), 1024, 600},
        {"portrait", usbsurf::builtInLayoutJson(), 600, 1024},
        {"large", usbsurf::builtInLayoutJson(), 1600, 600},
        {"pile", usbsurf::builtInCompactLayoutJson(), 1920, 1080},
    };
    bool first = true;
    GlWindow window;
    for (const Shape& shape : shapes) {
        WindowOptions options;
        options.hidden = true;
        options.width = shape.width;
        options.height = shape.height;
        options.samples = 4;
        std::string error;
        if (!window.create(options, error)) {
            std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
            GlWindow::quit();
            return kSkip;
        }
        window.setVsync(false);
        if (first) {
            prepareComparison(run, window);
            first = false;
        }
        usbsurf::FacadeLayout layout;
        CHECK(usbsurf::parseFacadeLayout(shape.layout, layout, error));
        int w = 0, h = 0;
        window.pixelSize(w, h);
        const Camera camera(packCamera(), layout.format);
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
        const UsbView view = carouselView();
        const usbsurf::Rect area =
            usbsurf::visibleArea(viewport.scale, viewport.offsetX, viewport.offsetY, static_cast<float>(w),
                                 static_cast<float>(h));
        renderer.setKey(sequence.restPose(true), view.keyName);
        // Deux images : le glissement et le fondu des pochettes atteignent leur état final
        for (const double now : {100000.0, 101000.0}) {
            renderer.render(view, camera, viewport, now);
            renderer.drawOverlay(view, area, w, h, now);
        }
        const ImageData image = grab(window);
        const usbsurf::CarouselGeometry g = usbsurf::carouselGeometry(area);

        // La fenêtre entière est couverte : le fond n'est jamais le noir d'effacement, coins compris
        for (const int x : {0, w - 1}) {
            for (const int y : {0, h - 1}) {
                CHECK(channelSum(image, x, y) > 0);
            }
        }
        // Scène -> pixel : la zone visible couvre la fenêtre à l'échelle de la scène
        const auto pixelX = [&](float sceneX) { return static_cast<int>(std::lround((sceneX - area.x) * viewport.scale)); };
        const auto pixelY = [&](float sceneY) { return static_cast<int>(std::lround((sceneY - area.y) * viewport.scale)); };
        const int back = channelSum(image, 1, 1);
        // La pochette centrale (damier) est dessinée à la place où ses contacts la cherchent
        const int cx = pixelX(g.center.x), cy = pixelY(g.center.y);
        CHECK(std::abs(channelSum(image, cx, cy) - back) > 60);
        const float reach = g.side * 0.45f;
        CHECK(std::abs(channelSum(image, pixelX(g.center.x - reach), cy) - back) > 60);
        CHECK(std::abs(channelSum(image, pixelX(g.center.x + reach), cy) - back) > 60);
        CHECK(std::abs(channelSum(image, cx, pixelY(g.center.y - reach)) - back) > 60);
        CHECK(usbsurf::carouselHit(g, g.center, 2, 4) == "carousel:item:0");
        // La légende, claire sur le fond, est centrée sous la pochette centrale
        {
            const float legendTop = g.floorY + g.side * 0.16f;
            double sum = 0;
            int count = 0;
            for (int y = std::max(0, pixelY(legendTop)); y < std::min(h, pixelY(legendTop + 30)); ++y) {
                for (int x = 0; x < w; ++x) {
                    if (channelSum(image, x, y) > 520) {
                        sum += x;
                        ++count;
                    }
                }
            }
            CHECK(count > 40);
            CHECK(count > 0 && std::abs(sum / count - cx) < w * 0.04);
        }
        // Plus grande que dans la scène seule : au moins un tiers de la plus petite dimension
        CHECK(g.side * viewport.scale >= std::min(w, h) * 0.3f);
        // Les flèches sont dans la fenêtre
        CHECK(pixelX(g.previous.x) >= 0 && pixelX(g.next.x + g.next.w) <= w);
        std::printf("%-10s fenetre %dx%d  pochette %.0f px\n", shape.name, w, h, g.side * viewport.scale);
        check(run, std::string("usb_carrousel_") + shape.name, image);
        renderer.destroy();
        window.destroy();
    }
    GlWindow::quit();
    return TEST_RESULT();
}
