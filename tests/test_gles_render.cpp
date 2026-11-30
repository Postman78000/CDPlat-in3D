// Rendu d'états de référence, avec une horloge figée, par le vrai UiController.
//   test_gles_render [--output dossier] [--references dossier] [--update]
//                    [--quality low|medium|high] [--size LxH]
// Sans --update, chaque image est comparée à sa référence (écart moyen <= 2
// niveaux sur 255). Code 77 : aucun contexte OpenGL ES 2.0 (test ignoré).

#include "../plugins/player_champagne_gles/core/quality.h"
#include "../plugins/player_champagne_gles/render/gl_window.h"
#include "../plugins/player_champagne_gles/render/scene.h"
#include "../plugins/player_champagne_web/layout_model.h"
#include "../plugins/player_champagne_web/ui_controller.h"
#include "../core/platform_paths.h"
#include "test_check.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <sstream>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

using namespace cdp3d;
using cdpui::UiController;
using cdpui::UiInput;
using Type = cdpui::UiInput::Type;
using std::chrono::milliseconds;
namespace fs = std::filesystem;

namespace {

constexpr int kSkip = 77;
constexpr double kMaxMeanDifference = 2.0;

class MockEngine : public IPlayerEngine {
public:
    void executeCommand(char) override {}
    bool isCDInitialized() const override { return true; }
    bool isPlaying() const override { return true; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 1; }
    void setEventCallback(std::function<void(const PlayerEvent&)>) override {}
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    unsigned capabilities() const override { return CAP_BLUETOOTH | CAP_IR | CAP_CD | CAP_AUDIO; }
};

// Un scénario complet : contrôleur, animations et horloge simulée
struct Player {
    MockEngine engine;
    std::unique_ptr<UiController> ui;
    Animator animator;
    ViewState view;
    double clock{100000};

    Player(const cdpui::LayoutModel& model, const Scene3dConfig& config)
        : animator(config, false, true) {
        ui = std::make_unique<UiController>(engine, model, cdpui::UiHooks{});
        step(16);
    }

    void step(double ms, const std::string& pressed = std::string()) {
        clock += ms;
        ui->tick(UiController::TimePoint(milliseconds(static_cast<long long>(clock))));
        view = ViewState::fromJson(ui->viewModel());
        animator.update(view, pressed, clock);
    }

    void tap(const std::string& widget) {
        ui->enqueueInput({Type::PointerDown, widget, 0, false});
        step(50, widget);
        ui->enqueueInput({Type::PointerUp, widget, 0, false});
        step(50);
    }

    void startPlaying() {
        tap("power");
        PlayerEvent cd{PlayerEvent::CD_INSERTED, 0, true, ""};
        cd.trackCount = 12;
        cd.trackDurations.assign(12, 215);
        cd.artist = "Miles Davis";
        cd.album = "Kind of Blue";
        cd.trackTitles = {"So What"};
        ui->enqueueEvent(cd);
        PlayerEvent playing{PlayerEvent::PLAY_STATE_CHANGED, 1, true, ""};
        playing.trackCount = 12;
        playing.currentTime = 83;
        ui->enqueueEvent(playing);
        step(100);
        step(2000);
    }
};

ImageData syntheticCover() {
    ImageData image;
    image.resize(512, 512);
    for (int y = 0; y < 512; ++y) {
        for (int x = 0; x < 512; ++x) {
            uint8_t* p = image.at(x, y);
            const float d = std::hypot(x - 330.0f, y - 190.0f);
            const bool disc = d < 130;
            p[0] = static_cast<uint8_t>(disc ? 230 : 20 + x / 8);
            p[1] = static_cast<uint8_t>(disc ? 150 : 40 + y / 6);
            p[2] = static_cast<uint8_t>(disc ? 60 : 110 + y / 5);
            p[3] = 255;
        }
    }
    return image;
}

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
    stbi_uc* pixels =
        stbi_load(cdp::pathToUtf8(reference).c_str(), &width, &height, &channels, 4);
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

} // namespace

int main(int argc, char* argv[]) {
    fs::path output;
    fs::path references = cdp::pathFromUtf8(CDP_TEST_REFERENCES);
    bool update = false;
    Quality quality = Quality::High;
    bool qualityForced = false;
    int width = 1024, height = 600;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output" && i + 1 < argc) {
            output = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--references" && i + 1 < argc) {
            references = cdp::pathFromUtf8(argv[++i]);
        } else if (arg == "--update") {
            update = true;
        } else if (arg == "--quality" && i + 1 < argc) {
            qualityForced = parseQuality(argv[++i], quality);
        } else if (arg == "--size" && i + 1 < argc) {
            const std::string size = argv[++i];
            width = std::atoi(size.c_str());
            height = std::atoi(size.substr(size.find('x') + 1).c_str());
        }
    }

    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    cdpui::LayoutModel model;
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    if (!cdpui::LayoutModel::parse(content.str(), model) ||
        !parseSceneResources(content.str(), layout, config, error)) {
        std::fprintf(stderr, "ressources.json illisible %s\n", error.c_str());
        return 1;
    }

    GlWindow window;
    WindowOptions options;
    options.hidden = true;
    options.width = width;
    options.height = height;
    options.samples = quality == Quality::Low ? 0 : 4;
    if (!window.create(options, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    std::printf("GL_RENDERER : %s\nGL_VERSION : %s\n", window.glString(GL_RENDERER).c_str(),
                window.glString(GL_VERSION).c_str());
    window.setVsync(false);

    if (!output.empty()) {
        fs::create_directories(output);
    }
    if (update) {
        fs::create_directories(references);
    }

    {
        SceneRenderer renderer(layout, config);
        const Uint64 start = SDL_GetTicksNS();
        if (!renderer.create(quality, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        std::printf("generation (%s) : %.0f ms\n", qualityName(quality),
                    (SDL_GetTicksNS() - start) / 1.0e6);

        // Les références ne valent que pour le niveau haut en 1024x600
        const bool compare = !qualityForced && width == 1024 && height == 600;
        const std::vector<int> spectrum = {5, 8, 11, 12, 9, 7, 10, 6, 4, 8, 5, 3, 6, 4, 2, 1};

        const auto capture = [&](const std::string& name, Player& player, bool withCover,
                                 const std::vector<int>& levels) {
            renderer.setCover(withCover ? syntheticCover() : ImageData());
            renderer.setSpectrum(levels, player.clock);
            Animator& animator = player.animator;
            animator.coverChanged(false, player.clock - 10000);
            if (withCover) {
                animator.coverChanged(true, player.clock - 9000);
            }
            const Camera camera(config.camera);
            int w = 0, h = 0;
            window.pixelSize(w, h);
            renderer.render(player.view, animator, camera, Viewport::fit(w, h), player.clock);
            gl.Finish();
            const ImageData full = window.readPixels();
            CHECK(gl.GetError() == GL_NO_ERROR);
            window.swap();
            const FrameStats stats = renderer.stats();
            std::printf("%-12s %3d appels, %6d triangles, %.1f Mo GPU\n", name.c_str(),
                        stats.drawCalls, stats.triangles,
                        renderer.gpuBytes() / (1024.0 * 1024.0));
            CHECK(stats.drawCalls <= 80);
            if (!output.empty()) {
                CHECK(writePng(output / (name + ".png"), full));
            }
            if (update && compare) {
                CHECK(writePng(references / (name + ".png"), half(full)));
            } else if (compare) {
                const fs::path file = references / (name + ".png");
                if (!fs::exists(file)) {
                    std::printf("  pas de reference pour %s\n", name.c_str());
                    return;
                }
                const double difference = meanDifference(half(full), file);
                std::printf("  ecart moyen : %.2f\n", difference);
                CHECK(difference >= 0 && difference <= kMaxMeanDifference);
            }
        };

        {
            Player player(model, config);
            player.step(2000);
            capture("repos", player, false, {});
        }
        {
            Player player(model, config);
            player.startPlaying();
            capture("lecture", player, true, spectrum);
            player.ui->enqueueInput({Type::PointerDown, "next", 0, false});
            player.step(20, "next");
            player.step(500, "next");
            capture("bouton", player, true, spectrum);
        }
        {
            Player player(model, config);
            player.startPlaying();
            player.tap("bluetooth");
            player.tap("bluetooth");
            PlayerEvent list{PlayerEvent::BLUETOOTH_DEVICE_LIST, 0, true, ""};
            list.bluetoothDevices = {{"Enceinte Salon", "AA:01", true, true},
                                     {"Casque audio", "AA:02", true, false},
                                     {"JBL Flip", "AA:03", false, false}};
            player.ui->enqueueEvent(list);
            player.step(100);
            player.step(1000);
            CHECK(player.view.btVisible);
            capture("bluetooth", player, true, spectrum);
        }
        {
            Player player(model, config);
            player.startPlaying();
            player.ui->enqueueInput({Type::PointerDown, "bluetooth", 0, false});
            player.step(20, "bluetooth");
            player.step(3100, "bluetooth");
            player.ui->enqueueInput({Type::PointerUp, "bluetooth", 0, false});
            player.ui->enqueueInput({Type::PinKey, "4", 0, false});
            player.ui->enqueueInput({Type::PinKey, "2", 0, false});
            player.step(20);
            player.step(600);
            CHECK(player.view.pinVisible);
            capture("code_pin", player, true, spectrum);
        }
        {
            Player player(model, config);
            player.startPlaying();
            PlayerEvent ir{PlayerEvent::IR_LEARNING, 0, true, ""};
            ir.irLearningStage = 1;
            ir.irButtonName = "Lecture / Pause";
            ir.irStepIndex = 1;
            ir.irTotalSteps = 9;
            player.ui->enqueueEvent(ir);
            player.step(100);
            player.step(1500);
            CHECK(player.view.irVisible);
            capture("apprentissage", player, true, spectrum);
        }
        // Perte puis recréation : toutes les ressources se reconstruisent
        renderer.destroy();
        CHECK(renderer.create(Quality::Low, error));
        {
            Player player(model, config);
            player.startPlaying();
            renderer.setSpectrum(spectrum, player.clock);
            int w = 0, h = 0;
            window.pixelSize(w, h);
            renderer.render(player.view, player.animator, Camera(config.camera),
                            Viewport::fit(w, h), player.clock);
            CHECK(gl.GetError() == GL_NO_ERROR);
            // Budgets du niveau bas (§7.2)
            std::printf("niveau bas   %3d appels, %6d sommets, %.1f Mo GPU\n",
                        renderer.stats().drawCalls, renderer.vertexCount(),
                        renderer.gpuBytes() / (1024.0 * 1024.0));
            CHECK(renderer.stats().drawCalls <= 40);
            CHECK(renderer.vertexCount() <= 30000);
            CHECK(renderer.gpuBytes() <= 24u * 1024 * 1024);
        }
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
