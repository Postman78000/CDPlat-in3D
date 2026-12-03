// Rendu du lecteur de CD en format compact (1920 x 300), au repos, main droite puis main gauche,
// comparé à des images de référence. Ignoré (code 77) sans contexte OpenGL ES 2.0.
//   test_compact_render [--output dossier] [--update]
#include "render_compare.h"

#include "../plugins/player_champagne_gles/render/scene.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "../plugins/player_champagne_web/layout_model.h"
#include "../plugins/player_champagne_web/ui_controller.h"

#include <chrono>
#include <fstream>
#include <memory>
#include <sstream>

using namespace cdp3d;
using cdpui::UiController;
using Type = cdpui::UiInput::Type;
using std::chrono::milliseconds;

namespace {

constexpr int kSkip = 77;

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

// Lecteur en lecture : contrôleur réel, horloge simulée (même scénario que test_gles_render)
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
    void startPlaying() {
        ui->enqueueInput({Type::PointerDown, "power", 0, false});
        step(50, "power");
        ui->enqueueInput({Type::PointerUp, "power", 0, false});
        step(50);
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
        step(5500);
        step(500);
    }
};

ImageData syntheticCover() {
    ImageData image;
    image.resize(512, 512);
    for (int y = 0; y < 512; ++y) {
        for (int x = 0; x < 512; ++x) {
            uint8_t* p = image.at(x, y);
            const bool disc = std::hypot(x - 330.0f, y - 190.0f) < 130;
            p[0] = static_cast<uint8_t>(disc ? 230 : 20 + x / 8);
            p[1] = static_cast<uint8_t>(disc ? 150 : 40 + y / 6);
            p[2] = static_cast<uint8_t>(disc ? 60 : 110 + y / 5);
            p[3] = 255;
        }
    }
    return image;
}

} // namespace

int main(int argc, char* argv[]) {
    RenderOptions options = parseRenderOptions(argc, argv, CDP_TEST_REFERENCES);

    std::ifstream in(CDP_TEST_LAYOUT_COMPACT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    SceneLayout layout;
    Scene3dConfig config;
    cdpui::LayoutModel model;
    std::string error;
    if (!cdpui::LayoutModel::parse(content.str(), model) ||
        !parseSceneResources(content.str(), layout, config, error)) {
        std::fprintf(stderr, "ressources_compact.json illisible : %s\n", error.c_str());
        return 1;
    }
    config.textureDir = CDP_TEST_TEXTURES;

    GlWindow window;
    WindowOptions windowOptions;
    windowOptions.hidden = true;
    windowOptions.width = static_cast<int>(config.format.width);
    windowOptions.height = static_cast<int>(config.format.height);
    windowOptions.samples = 4;
    if (!window.create(windowOptions, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    window.setVsync(false);
    prepareComparison(options, window);

    for (const bool left : {false, true}) {
        SceneLayout sceneLayout = layout;
        Scene3dConfig sceneConfig = config;
        if (left) {
            swapBlocks(sceneLayout, sceneConfig);
        }
        SceneRenderer renderer(sceneLayout, sceneConfig);
        if (!renderer.create(Quality::High, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        Animator animator(sceneConfig, false, true);
        ViewState view;
        const Camera camera(sceneConfig.camera, sceneConfig.format);
        int w = 0, h = 0;
        window.pixelSize(w, h);
        CHECK(w == 1920 && h == 300);
        renderer.render(view, animator, camera, Viewport::fit(w, h, sceneConfig.format), 100000);
        const ImageData image = grab(window);
        check(options, left ? "cd_compact_gauche" : "cd_compact_droite", image);
        CHECK(renderer.stats().drawCalls <= 80);

        // En lecture : titre, temps, spectre et pochette dans l'afficheur compact
        Player player(model, sceneConfig);
        player.startPlaying();
        const std::vector<int> spectrum = {5, 8, 11, 12, 9, 7, 10, 6, 4, 8, 5, 3, 6, 4, 2, 1};
        renderer.setCover(syntheticCover());
        renderer.setSpectrum(spectrum, player.clock);
        player.animator.coverChanged(false, player.clock - 10000);
        player.animator.coverChanged(true, player.clock - 9000);
        renderer.render(player.view, player.animator, camera,
                        Viewport::fit(w, h, sceneConfig.format), player.clock);
        const ImageData playing = grab(window);
        check(options, left ? "cd_compact_lecture_gauche" : "cd_compact_lecture_droite", playing);

        // Tiroir ouvert : trou de l'axe du moteur et fente de la diode laser
        Player opening(model, sceneConfig);
        opening.ui->enqueueInput({Type::PointerDown, "power", 0, false});
        opening.step(50, "power");
        opening.ui->enqueueInput({Type::PointerUp, "power", 0, false});
        opening.step(50);
        PlayerEvent inserted{PlayerEvent::CD_INSERTED, 0, true, ""};
        inserted.trackCount = 12;
        inserted.trackDurations.assign(12, 215);
        opening.ui->enqueueEvent(inserted);
        opening.step(100);
        opening.step(1700);   // tiroir ouvert, avant la dépose du disque
        Camera above(sceneConfig.camera, sceneConfig.format);
        above.setAngles(0, 45);   // vue plongeante : le fond du logement devient visible
        renderer.render(opening.view, opening.animator, above, Viewport::fit(w, h, sceneConfig.format),
                        opening.clock);
        check(options, left ? "cd_compact_tiroir_gauche" : "cd_compact_tiroir_droite", grab(window));
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
