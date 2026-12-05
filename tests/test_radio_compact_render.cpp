// Rendu des trois façades compactes du tuner (1920 x 300), main droite puis main gauche, comparé à
// des images de référence. Ignoré (code 77) sans contexte OpenGL ES 2.0.
//   test_radio_compact_render [--output dossier] [--update]
#include "test_check.h"
#include "radio_scenario.h"
#include "render_compare.h"

#include "gles_core/ui_settings.h"
#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"

#include <cstdio>
#include <string>

using namespace cdp3d;

namespace {
constexpr int kSkip = 77;
const char* const kFinishes[] = {"champagne", "noir", "argent"};   // finition d'origine de chaque façade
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

    for (const bool left : {false, true}) {
        for (int facade = 1; facade <= 3; ++facade) {
            radio3d::FacadeLayout layout;
            CHECK(radio3d::parseFacadeLayout(radio3d::builtInCompactLayoutJson(), facade, layout, error));
            CHECK(layout.format.width == 1920 && layout.format.height == 300);
            if (left) {
                radio3d::swapBlocks(layout);
            }
            const Camera camera(packCamera(), layout.format);
            int w = 0, h = 0;
            window.pixelSize(w, h);
            CHECK(w == 1920 && h == 300);
            const Viewport viewport = Viewport::fit(w, h, layout.format);

            radio3d::RadioStyle style;
            CHECK(parseFinish(kFinishes[facade - 1], style.finish));
            style.textureDir = CDP_TEST_TEXTURES;
            radio3d::RadioRenderer renderer(layout, style);
            if (!renderer.create(Quality::High, error)) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            const auto capture = [&](const std::string& scene, const webradio::RadioView& view) {
                renderer.render(view, camera, viewport, 100000);
                renderer.render(view, camera, viewport, 101000);
                const ImageData image = grab(window);
                CHECK(renderer.stats().drawCalls <= 250);
                check(run, "radio_compact_facade" + std::to_string(facade) + "_" + scene +
                               (left ? "_gauche" : "_droite"), image);
            };
            RadioScenario playing(facade);
            playing.play(facade);
            capture("lecture", playing.ui->view());
            RadioScenario standby(facade);
            standby.step(100);
            capture("veille", standby.ui->view());
            if (facade == 1) {
                RadioScenario popup(facade);
                popup.play(facade);
                popup.tap("country");
                popup.backend.event(webradio::RadioEvent::Type::CountriesLoaded);
                std::vector<webradio::Country> countries;
                int count = 1234;
                for (const webradio::Country& c : webradio::knownCountries()) {
                    countries.push_back({c.code, c.name, count % 997 + 3});
                    count += 389;
                }
                popup.backend.pending.back().countries = countries;
                popup.backend.pending.back().source = webradio::Source::Network;
                popup.step(100);
                capture("pays", popup.ui->view());
                RadioScenario search(facade);
                search.play(facade);
                search.tap("search");
                search.backend.event(webradio::RadioEvent::Type::FullListLoaded);
                webradio::Band all;
                all.country = "FR";
                for (const char* name : {"Radio Contact", "Radio 1", "Radio Nostalgie", "Jazz FM"}) {
                    webradio::Station s = mockStation(static_cast<int>(all.stations.size()) + 100);
                    s.name = name;
                    all.stations.push_back(s);
                }
                search.backend.pending.back().band = all;
                search.backend.pending.back().source = webradio::Source::Network;
                search.step(100);
                search.tap("cle:R");
                search.input(webradio::RadioInput::Type::PointerDown, "cle:A");
                search.step(100);
                capture("recherche", search.ui->view());
            }
        }
    }
    GlWindow::quit();
    return TEST_RESULT();
}
