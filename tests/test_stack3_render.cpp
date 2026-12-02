// Mini-chaîne à trois boîtiers (CD, tuner, USB) : arrivée sur le lecteur USB, comparée aux
// références. La première image doit être celle de l'appareil quitté, vu de face.
//   test_stack3_render [--output dossier] [--update]
// Code 77 : aucun contexte OpenGL ES 2.0 (test ignoré)
#include "test_check.h"
#include "radio_scenario.h"
#include "render_compare.h"

#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"
#include "render/usb_scene.h"
#include "usb/surface/usb_layout.h"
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

ViewState cdView(const SceneLayout& layout) {
    ViewState view;
    for (const ButtonLayout& button : layout.buttons) {
        view.buttons[button.name] = {false, false, false};
    }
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
        radio3d::FacadeLayout radioFacade;
        CHECK(radio3d::parseFacadeLayout(radio3d::builtInLayoutJson(), 1, radioFacade, error));
        radio3d::RadioStyle radioStyle;
        radioStyle.textureDir = CDP_TEST_TEXTURES;
        radio3d::RadioRenderer tuner(radioFacade, radioStyle);
        usbsurf::FacadeLayout usbFacade;
        CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInLayoutJson(), usbFacade, error));
        usb3d::UsbStyle usbStyle;
        usbStyle.textureDir = CDP_TEST_TEXTURES;
        usb3d::UsbRenderer usb(usbFacade, usbStyle);
        if (!cd.create(Quality::High, error) || !tuner.create(Quality::High, error) ||
            !usb.create(Quality::High, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        const Camera camera(config.camera);
        const Viewport viewport = Viewport::fit(1024, 600);
        const std::vector<glm::vec3> points =
            playerBoundingPoints(config.sequence, config.buttonShape.height, {});
        RadioScenario radioOff(1);
        radioOff.step(100);
        const webradio::RadioView dark = radioOff.ui->view();
        cdpusb::UsbView standby;       // façade en veille : afficheurs noirs
        const ViewState off = cdView(layout);
        Animator resting(config, true, false);
        resting.update(off, "", 0);

        const auto stack = [&](float recoil, float pivotY, double now) {
            std::vector<StackBox> boxes;
            boxes.push_back({0.0f, cd.boundingPoints(), [&](const StackFrame& frame) {
                                 cd.renderInScene(off, resting, camera, frame, now);
                             }});
            boxes.push_back({kStackStep, points, [&](const StackFrame& frame) {
                                 tuner.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                                playerDepth(config.sequence),
                                                config.sequence.bodyColor,
                                                config.sequence.bodyRoughness);
                                 tuner.draw(dark, frame.viewProjection, frame.eye,
                                            frame.rotation, frame.pixelScale, now);
                             }});
            boxes.push_back({2 * kStackStep, points, [&](const StackFrame& frame) {
                                 usb.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                              playerDepth(config.sequence),
                                              config.sequence.bodyColor,
                                              config.sequence.bodyRoughness);
                                 usb.draw(standby, frame.viewProjection, frame.eye,
                                          frame.rotation, frame.pixelScale, now);
                             }});
            renderStack(config.sequence, recoil, pivotY, boxes, camera, viewport);
            return grab(window);
        };

        // Façade USB seule, vue de face
        usb.render(standby, camera, viewport, 10);
        const ImageData usbRest = grab(window);

        // Au repos devant le boîtier USB : indiscernable de sa façade seule
        const double arrived = difference(stack(0.0f, 2 * kStackStep, 10), usbRest);
        std::printf("arrivee : USB %.2f\n", arrived);
        CHECK(arrived <= run.maxDifference);

        // Vers le lecteur USB depuis le tuner : recul, pause, retour
        StackSequence arrival;
        arrival.configure(config.sequence);
        arrival.start(0);
        for (const auto& [name, time] :
             {std::pair<const char*, double>{"vers_usb_recul", 500},
              {"vers_usb_pause", 1300},
              {"vers_usb_retour", 2100}}) {
            const float recoil = arrival.recoil(time);
            const bool returning = arrival.state(time) == StackSequence::State::Return;
            // Départ du tuner (hauteur 1), arrivée sur l'USB (hauteur 2)
            const float travel = stackTravel(returning, recoil);
            check(run, name, stack(recoil, kStackStep * (1 + travel), time));
        }
        const double atRest = difference(stack(0.0f, 2 * kStackStep, 3000), usbRest);
        CHECK(atRest <= run.maxDifference);
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
