// Mini-chaîne : images des phases dans les deux sens, comparées aux références.
// La première image doit être celle de l'appareil quitté, vu de face.
//   test_stack_render [--output dossier] [--update]
// Code 77 : aucun contexte OpenGL ES 2.0 (test ignoré)
#include "test_check.h"
#include "radio_scenario.h"
#include "render_compare.h"

#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"
#include "gles_core/gl_window.h"
#include "gles_core/stack.h"
#include "../plugins/player_champagne_gles/core/animator.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "../plugins/player_champagne_gles/render/scene.h"
#include "gles_test_data.h"

#include <cstdio>

using namespace cdp3d;

namespace {

constexpr int kSkip = 77;

ViewState cdView(const SceneLayout& layout, bool power) {
    ViewState view;
    for (const ButtonLayout& button : layout.buttons) {
        view.buttons[button.name] = {power && button.name == "power", power, false};
    }
    view.power = view.lcdEnabled = view.eqEnabled = power;
    view.lcdTop = "CD PLAYER";
    view.lcdBottom = "READY";
    return view;
}

} // namespace

int main(int argc, char* argv[]) {
    RenderOptions run = parseRenderOptions(argc, argv, CDP_TEST_REFERENCES);

    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readResources(), layout, config, error));
    config.textureDir = CDP_TEST_TEXTURES;

    GlWindow window;
    WindowOptions options;
    options.hidden = true;
    options.width = 1024;
    options.height = 600;
    options.samples = 4;
    if (!window.create(options, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    window.setVsync(false);
    prepareComparison(run, window);
    {
        SceneRenderer cd(layout, config);
        radio3d::FacadeLayout facade;
        CHECK(radio3d::parseFacadeLayout(radio3d::builtInLayoutJson(), 1, facade, error));
        radio3d::RadioStyle style;
        style.textureDir = CDP_TEST_TEXTURES;
        radio3d::RadioRenderer tuner(facade, style);
        if (!cd.create(Quality::High, error) || !tuner.create(Quality::High, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        const Camera camera(config.camera);
        const Viewport viewport = Viewport::fit(1024, 600);
        const std::vector<glm::vec3> radioPoints =
            playerBoundingPoints(config.sequence, config.buttonShape.height, {});
        RadioScenario radioOff(1);
        radioOff.step(100);
        const webradio::RadioView dark = radioOff.ui->view();

        // Image d'une pose de la pile
        const auto stack = [&](const Animator& animator, const ViewState& view, float recoil,
                               float pivotY, double now) {
            std::vector<StackBox> boxes;
            boxes.push_back({0.0f, cd.boundingPoints(), [&](const StackFrame& frame) {
                                 cd.renderInScene(view, animator, camera, frame, now);
                             }});
            boxes.push_back({kStackStep, radioPoints, [&](const StackFrame& frame) {
                                 tuner.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                                playerDepth(config.sequence),
                                                config.sequence.bodyColor,
                                                config.sequence.bodyRoughness);
                                 tuner.draw(dark, frame.viewProjection, frame.eye,
                                            frame.rotation, frame.pixelScale, now);
                             }});
            renderStack(config.sequence, recoil, pivotY, boxes, camera, viewport);
            return grab(window);
        };

        // Repos du lecteur éteint, vu normalement
        Animator resting(config, true, false);
        const ViewState off = cdView(layout, false);
        resting.update(off, "", 0);
        cd.render(off, resting, camera, viewport, 10);
        const ImageData cdRest = grab(window);
        // Repos du tuner éteint
        tuner.render(dark, camera, viewport, 10);
        const ImageData radioRest = grab(window);

        // Première image de chaque sens : la façade quittée, au pixel près
        const double fromCd = difference(stack(resting, off, 0.0f, 0.0f, 10), cdRest);
        const double fromRadio =
            difference(stack(resting, off, 0.0f, kStackStep, 10), radioRest);
        std::printf("premiere image : CD %.2f, tuner %.2f\n", fromCd, fromRadio);
        CHECK(fromCd <= run.maxDifference);
        CHECK(fromRadio <= run.maxDifference);

        // Vers le tuner : recul, pause, retour
        StackSequence arrival;
        arrival.configure(config.sequence);
        arrival.start(0);
        for (const auto& [name, time] :
             {std::pair<const char*, double>{"vers_tuner_recul", 500},
              {"vers_tuner_pause", 1300},
              {"vers_tuner_retour", 2100}}) {
            const float recoil = arrival.recoil(time);
            const bool returning = arrival.state(time) == StackSequence::State::Return;
            check(run, name, stack(resting, off, recoil,
                                   kStackStep * stackTravel(returning, recoil), time));
        }
        // Arrivée : la façade du tuner de face
        const double atRest = difference(stack(resting, off, 0.0f, kStackStep, 3000), radioRest);
        CHECK(atRest <= run.maxDifference);

        // Vers le lecteur de CD : la séquence du lecteur, tiroir et disque
        // Pochette de synthèse, imprimée sur le disque : la séquence ne l'attend pas
        ImageData cover;
        cover.resize(256, 256);
        for (int y = 0; y < 256; ++y) {
            for (int x = 0; x < 256; ++x) {
                uint8_t* p = cover.at(x, y);
                const bool disc = (x - 165) * (x - 165) + (y - 95) * (y - 95) < 65 * 65;
                p[0] = static_cast<uint8_t>(disc ? 230 : 20 + x / 4);
                p[1] = static_cast<uint8_t>(disc ? 150 : 40 + y / 3);
                p[2] = static_cast<uint8_t>(disc ? 60 : 110 + y / 3);
                p[3] = 255;
            }
        }
        cd.setCover(cover);
        Animator animator(config, false, false);
        animator.update(off, "", 0);
        animator.coverChanged(true, 0);
        const ViewState on = cdView(layout, true);
        animator.update(on, "", 100);
        double now = 100;
        for (const auto& [name, time] :
             {std::pair<const char*, double>{"vers_cd_recul", 600},
              {"vers_cd_ouverture", 1500},
              {"vers_cd_depose", 2300},
              {"vers_cd_fermeture", 3100},
              {"vers_cd_retour", 4000}}) {
            while (now + 16 < time) {
                now += 16;
                animator.update(on, "", now);
            }
            animator.update(on, "", time);
            now = time;
            const float recoil = animator.recoil(time);
            const bool returning = animator.sequenceState() == SequenceState::Return;
            CHECK(animator.sequenceRunning());
            check(run, name, stack(animator, on, recoil,
                                   kStackStep * (1 - stackTravel(returning, recoil)), time));
        }
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
