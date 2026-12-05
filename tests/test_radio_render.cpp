// Rendu des façades du tuner comparé à des images de référence.
//   test_radio_render [--output dossier] [--update] [--facade N] [--quality q]
// Une image sans référence est signalée sans échec. Code 77 : aucun contexte
// OpenGL ES 2.0 (test ignoré)
#include "test_check.h"
#include "radio_scenario.h"

#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"
#include "gles_core/gl_window.h"
#include "core/platform_paths.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <stb_image.h>
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace fs = std::filesystem;
using namespace cdp3d;
using webradio::RadioInput;

namespace {

constexpr int kSkip = 77;
constexpr double kMaxMeanDifference = 2.0;
constexpr double kMaxMeanDifferenceSoftware = 2.5;

// Moyenne par blocs de 2x2 : références plus légères, moins sensibles au GPU
ImageData half(const ImageData& in) {
    ImageData out;
    out.resize(in.width / 2, in.height / 2);
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            for (int c = 0; c < 4; ++c) {
                out.at(x, y)[c] = static_cast<uint8_t>(
                    (in.at(2 * x, 2 * y)[c] + in.at(2 * x + 1, 2 * y)[c] +
                     in.at(2 * x, 2 * y + 1)[c] + in.at(2 * x + 1, 2 * y + 1)[c] + 2) / 4);
            }
        }
    }
    return out;
}

bool writePng(const fs::path& path, const ImageData& image) {
    return stbi_write_png(cdp::pathToUtf8(path).c_str(), image.width, image.height, 4,
                          image.rgba.data(), image.width * 4) != 0;
}

double meanDifference(const ImageData& a, const fs::path& reference) {
    int width = 0, height = 0, channels = 0;
    std::string bytes;
    FILE* file = std::fopen(cdp::pathToUtf8(reference).c_str(), "rb");
    if (!file) {
        return -1;
    }
    char buffer[65536];
    for (size_t got; (got = std::fread(buffer, 1, sizeof(buffer), file)) > 0;) {
        bytes.append(buffer, got);
    }
    std::fclose(file);
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes.data()),
                                            static_cast<int>(bytes.size()), &width, &height,
                                            &channels, 4);
    if (!pixels || width != a.width || height != a.height) {
        stbi_image_free(pixels);
        return -1;
    }
    double sum = 0;
    for (size_t i = 0; i < a.rgba.size(); ++i) {
        if (i % 4 != 3) {
            sum += std::abs(static_cast<int>(a.rgba[i]) - static_cast<int>(pixels[i]));
        }
    }
    stbi_image_free(pixels);
    return sum / (static_cast<double>(a.width) * a.height * 3);
}

const char* const kFinishes[] = {"champagne", "argent", "noir"};

} // namespace

int main(int argc, char* argv[]) {
    fs::path output;
    fs::path references = cdp::pathFromUtf8(CDP_TEST_REFERENCES);
    bool update = false;
    int only = 0;
    Quality quality = Quality::High;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output" && i + 1 < argc) {
            output = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--update") {
            update = true;
        } else if (arg == "--facade" && i + 1 < argc) {
            only = std::atoi(argv[++i]);
        } else if (arg == "--quality" && i + 1 < argc) {
            parseQuality(argv[++i], quality);
        }
    }

    GlWindow window;
    WindowOptions options;
    options.hidden = true;
    options.width = 1024;
    options.height = 600;
    options.samples = quality == Quality::Low ? 0 : 4;
    std::string error;
    if (!window.create(options, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    window.setVsync(false);
    const bool compare = quality == Quality::High;
    const double maxDifference = isSoftwareRenderer(window.glString(GL_RENDERER))
                                     ? kMaxMeanDifferenceSoftware
                                     : kMaxMeanDifference;
    if (!output.empty()) {
        fs::create_directories(output);
    }
    if (update) {
        fs::create_directories(references);
    }
    const Camera camera;
    const Viewport viewport = Viewport::fit(1024, 600);

    for (int facade = 1; facade <= 3; ++facade) {
        if (only != 0 && only != facade) {
            continue;
        }
        radio3d::FacadeLayout layout;
        CHECK(radio3d::parseFacadeLayout(radio3d::builtInLayoutJson(), facade, layout, error));
        for (int finish = 0; finish < 3; ++finish) {
            radio3d::RadioStyle style;
            CHECK(parseFinish(kFinishes[finish], style.finish));
            style.textureDir = CDP_TEST_TEXTURES;
            radio3d::RadioRenderer renderer(layout, style);
            if (!renderer.create(quality, error)) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            CHECK(renderer.finishMapped());
            const auto capture = [&](const std::string& scene, const webradio::RadioView& view) {
                // Deux images : les animations atteignent leur état final
                renderer.render(view, camera, viewport, 100000);
                renderer.render(view, camera, viewport, 101000);
                gl.Finish();
                const ImageData full = window.readPixels();
                CHECK(gl.GetError() == GL_NO_ERROR);
                window.swap();
                CHECK(renderer.stats().drawCalls <= 200);
                // La façade doit être visible, même en veille
                size_t visible = 0;
                for (size_t i = 0; i < full.rgba.size(); i += 4) {
                    visible += full.rgba[i] + full.rgba[i + 1] + full.rgba[i + 2] > 30 ? 1 : 0;
                }
                CHECK(visible > full.rgba.size() / 4 / 3);
                const std::string name = "facade" + std::to_string(facade) + "_" + scene + "_" +
                                         kFinishes[finish];
                std::printf("%-34s %3d appels, %6d triangles", name.c_str(),
                            renderer.stats().drawCalls, renderer.stats().triangles);
                if (!output.empty()) {
                    CHECK(writePng(output / (name + ".png"), full));
                }
                const fs::path file = references / (name + ".png");
                if (update && compare) {
                    CHECK(writePng(file, half(full)));
                } else if (compare && fs::exists(file)) {
                    const double difference = meanDifference(half(full), file);
                    std::printf(", ecart moyen %.2f", difference);
                    CHECK(difference >= 0 && difference <= maxDifference);
                } else if (compare) {
                    std::printf(", pas de reference");
                }
                std::printf("\n");
            };

            RadioScenario playing(facade);
            playing.play(facade);
            capture("lecture", playing.ui->view());

            // Les autres situations dans la finition d'origine de la façade
            if (layout.originalFinish != kFinishes[finish]) {
                continue;
            }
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
            search.input(RadioInput::Type::PointerDown, "cle:A");
            search.step(100);
            capture("recherche", search.ui->view());

            RadioScenario full(facade, true);
            full.play(facade);
            full.input(RadioInput::Type::PointerDown, "preset5");
            full.step(1200);   // appui long en cours
            capture("memoires", full.ui->view());

            RadioScenario standby(facade);
            standby.step(100);
            capture("veille", standby.ui->view());

            RadioScenario missing(facade);
            missing.play(facade);
            missing.backend.state(webradio::StreamState::NoDecoder);
            missing.backend.event(webradio::RadioEvent::Type::DecoderMissing);
            missing.backend.pending.back().lines =
                cdpaac::decoderHelp(cdpaac::SystemInfo{true, false, "", ""}, "");
            missing.step(100);
            capture("decodeur", missing.ui->view());
        }
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
