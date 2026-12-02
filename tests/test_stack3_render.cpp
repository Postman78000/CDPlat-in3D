// Mini-chaîne à trois boîtiers (CD, tuner, USB) : arrivée sur le lecteur USB, comparée aux
// références. La première image doit être celle de l'appareil quitté, vu de face.
//   test_stack3_render [--output dossier] [--update]
// Code 77 : aucun contexte OpenGL ES 2.0 (test ignoré)
// Exigences couvertes : EF-ANI-02 à 04, EF-NAV-04
#include "test_check.h"
#include "radio_scenario.h"
#include "render_compare.h"

#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"
#include "render/usb_scene.h"
#include "usb/surface/key_sequence.h"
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

        // Pile complète. `animated` : la vue du lecteur USB et les points de la clé qui arrive
        const cdpusb::UsbView* usbView = &standby;
        std::vector<glm::vec3> usbPoints = points;
        const SequenceConfig* sequence = &config.sequence;
        bool inPlace = false;          // insertion de la clé : seul le lecteur USB est cadré
        const auto stack = [&](float recoil, float pivotY, double now) {
            std::vector<StackBox> boxes;
            boxes.push_back({0.0f, cd.boundingPoints(), [&](const StackFrame& frame) {
                                 cd.renderInScene(off, resting, camera, frame, now);
                             },
                             !inPlace});
            boxes.push_back({kStackStep, points, [&](const StackFrame& frame) {
                                 tuner.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                                playerDepth(config.sequence),
                                                config.sequence.bodyColor,
                                                config.sequence.bodyRoughness);
                                 tuner.draw(dark, frame.viewProjection, frame.eye,
                                            frame.rotation, frame.pixelScale, now);
                             },
                             !inPlace});
            boxes.push_back({2 * kStackStep, usbPoints, [&](const StackFrame& frame) {
                                 usb.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                              playerDepth(config.sequence),
                                              config.sequence.bodyColor,
                                              config.sequence.bodyRoughness);
                                 usb.draw(*usbView, frame.viewProjection, frame.eye,
                                          frame.rotation, frame.pixelScale, now);
                             }});
            renderStack(*sequence, recoil, pivotY, boxes, camera, viewport);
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

        // Insertion et retrait de la clé, le lecteur USB étant affiché : le pivot reste sur lui,
        // avec les angles de la séquence de la clé (−25° et +10°)
        SequenceConfig keyAngles = config.sequence;
        keyAngles.yawDeg = usbFacade.sequence.yawDeg;
        keyAngles.pitchDeg = usbFacade.sequence.pitchDeg;
        sequence = &keyAngles;
        inPlace = true;
        cdpusb::UsbView lit;
        lit.power = true;
        lit.hasKey = true;
        lit.keyName = "MUSIQUE-NAS";
        lit.screen = cdpusb::Screen::Scanning;
        lit.scanning = true;
        lit.led = cdpusb::LedState::Steady;
        lit.trackCount = 412;
        lit.albumCount = 31;
        usbView = &lit;
        const std::vector<glm::vec3> keyPoints = usb.keyPoints();
        usbPoints = points;
        usbPoints.insert(usbPoints.end(), keyPoints.begin(), keyPoints.end());
        for (const bool inserting : {true, false}) {
            usbsurf::KeySequence motion;
            motion.configure(usbFacade.sequence);
            motion.start(inserting ? usbsurf::KeyMotion::Insert : usbsurf::KeyMotion::Remove, 0);
            const std::vector<std::pair<const char*, double>> phases =
                inserting ? std::vector<std::pair<const char*, double>>{{"cle_insertion_1_recul", 300},
                                                                      {"cle_insertion_2_apparition", 700},
                                                                      {"cle_insertion_3_approche", 1050},
                                                                      {"cle_insertion_4_clic", 1560},
                                                                      {"cle_insertion_5_retour", 2000},
                                                                      {"cle_insertion_6_fin", 2500}}
                          : std::vector<std::pair<const char*, double>>{{"cle_retrait_1_recul", 300},
                                                                      {"cle_retrait_2_extraction", 750},
                                                                      {"cle_retrait_3_eloignement", 1100},
                                                                      {"cle_retrait_4_retour", 1600},
                                                                      {"cle_retrait_5_fin", 2200}};
            for (const auto& [name, time] : phases) {
                usb.setKey(motion.pose(time), lit.keyName);
                check(run, name, stack(motion.recoil(time), 2 * kStackStep, time));
            }
        }
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
