// Pile de trois appareils compacts (1920 x 1080) : géométrie et pointage (sans GPU), puis rendu au
// repos et en pleine séquence, main droite et main gauche, comparé à des images de référence.
// Ignoré (code 77) sans contexte OpenGL ES 2.0 pour la partie rendu.
//   test_stack_compact [--output dossier] [--update]
#include "test_check.h"
#include "radio_scenario.h"
#include "render_compare.h"

#include "radio/surface/radio_layout.h"
#include "render/radio_scene.h"
#include "render/usb_scene.h"
#include "usb/surface/usb_layout.h"
#include "gles_core/feet.h"
#include "gles_core/finish.h"
#include "gles_core/pile.h"
#include "gles_core/stack.h"
#include "../plugins/player_champagne_gles/core/animator.h"
#include "../plugins/player_champagne_gles/core/scene_config.h"
#include "../plugins/player_champagne_gles/render/scene.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace cdp3d;

namespace {

constexpr int kSkip = 77;

std::string readFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

ViewState darkCd(const SceneLayout& layout) {
    ViewState view;
    for (const ButtonLayout& button : layout.buttons) {
        view.buttons[button.name] = {false, false, false};
    }
    return view;
}

// Géométrie de la pile et pointage : sans contexte graphique
void checkGeometry(const SceneLayout& cdLayout) {
    const SceneFormat appliance = kCompactFormat;
    const SceneFormat pile = pileFormat(appliance);
    CHECK(pile.width == 1920 && pile.height == 1080);
    CHECK(pile.width <= kMaxSceneWidth && pile.height <= kMaxStackHeight);
    // Marge basse, pied, appareil, pied, appareil, pied, appareil, marge haute
    CHECK(pileOffset(0, appliance) == 70 && pileOffset(1, appliance) == 410 &&
          pileOffset(2, appliance) == 750);
    CHECK(pileOffset(2, appliance) + appliance.height + pileSettings().margin == pile.height);
    // Un pied, un jeu entre appareils ou une marge n'ont pas de destinataire
    CHECK(pileIndexAt(10, appliance) == -1 && pileIndexAt(50, appliance) == -1);
    CHECK(pileIndexAt(70, appliance) == 0 && pileIndexAt(369.9f, appliance) == 0);
    CHECK(pileIndexAt(380, appliance) == -1 && pileIndexAt(420, appliance) == 1);
    CHECK(pileIndexAt(800, appliance) == 2 && pileIndexAt(1060, appliance) == -1);

    // Pointage : le point de la pile sous un bouton arrive dans le repère de l'appareil
    const Camera camera(packCamera(), pile);
    const ButtonLayout* play = cdLayout.button("play");
    CHECK(play != nullptr);
    if (!play) {
        return;
    }
    for (int index = 0; index < kPileCount; ++index) {
        const float top = pileOffset(index, appliance) + appliance.height;   // hauteur monde du haut
        const Camera view = camera.forFrame(top);
        const Point local{play->rect.cx(), play->rect.cy()};
        // Position à l'écran du centre du bouton, vue de face (z = 0), dans le repère de la pile
        const Point screen{local.x, pile.height - (top - local.y)};
        const Point back = view.unproject(screen, 0.0f);
        CHECK(std::abs(back.x - local.x) < 1e-3f && std::abs(back.y - local.y) < 1e-3f);
        const Point plane = camera.unproject(screen, 0.0f);
        CHECK(pileIndexAt(pile.height - plane.y, appliance) == index);
        // Et le chemin inverse : la projection du rectangle revient à l'écran de la pile
        const Point projected = view.project(local, 0.0f);
        CHECK(std::abs(projected.x - screen.x) < 1e-3f && std::abs(projected.y - screen.y) < 1e-3f);
    }
}

} // namespace

// Colonnes de commandes communes aux trois appareils : précédent, lecture, suivant, stop et muet
// alignés, marche alignée et décalée à droite ; case 0 : répertoire (USB), pays (tuner), éjecter (CD)
void checkControlColumns(const SceneLayout& cd) {
    std::string error;
    const auto cdX = [&cd](const char* name) {
        const ButtonLayout* button = cd.button(name);
        CHECK(button != nullptr);
        return button ? button->rect.x : -1.0f;
    };
    usbsurf::FacadeLayout usb;
    CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInCompactLayoutJson(), usb, error));
    const auto usbX = [&usb](const char* command) {
        const usbsurf::Element* key = usb.byCommand(command);
        CHECK(key != nullptr);
        return key ? key->rect.x : -1.0f;
    };
    CHECK(!usb.slider.hasMute());
    CHECK(cd.button("mute") && cd.button("mute")->block == Block::Controls);
    const float slot[] = {110, 210, 310, 410, 510, 610};
    const char* const names[] = {"", "previous", "play", "next", "stop", "mute"};
    for (int i = 1; i < 6; ++i) {
        CHECK(cdX(names[i]) == slot[i] && usbX(names[i]) == slot[i]);
    }
    CHECK(cdX("eject") == slot[0] && usbX("source") == slot[0]);
    const float power = cdX("power");
    CHECK(power > slot[5] + 90 + 10 && usbX("power") == power);
    for (int facade = 1; facade <= 3; ++facade) {
        radio3d::FacadeLayout radio;
        CHECK(radio3d::parseFacadeLayout(radio3d::builtInCompactLayoutJson(), facade, radio, error));
        const auto radioX = [&radio](const char* id) {
            const radio3d::Element* e = radio.find(id);
            CHECK(e != nullptr);
            return e ? e->rect.x : -1.0f;
        };
        CHECK(radioX("country") == slot[0]);
        for (int i = 1; i < 6; ++i) {
            CHECK(radioX(names[i]) == slot[i]);
        }
        CHECK(radioX("power") == power);
    }
}

int main(int argc, char* argv[]) {
    RenderOptions run = parseRenderOptions(argc, argv, CDP_TEST_REFERENCES);

    const std::string text = readFile(CDP_TEST_LAYOUT_COMPACT);
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(text, layout, config, error));
    config.textureDir = CDP_TEST_TEXTURES;
    checkGeometry(layout);
    checkControlColumns(layout);

    GlWindow window;
    WindowOptions options;
    options.hidden = true;
    options.width = 1920;
    options.height = 1080;
    options.samples = 4;
    if (!window.create(options, error)) {
        std::fprintf(stderr, "IGNORE : %s\n", error.c_str());
        GlWindow::quit();
        return kSkip;
    }
    window.setVsync(false);
    prepareComparison(run, window);

    const SceneFormat pile = pileFormat(config.format);
    // Essai visuel d'une autre finition (images de référence : champagne) :
    //   CDP_TEST_FINISH=noir|argent|acajou
    Finish finish = Finish::Champagne;
    if (const char* chosen = std::getenv("CDP_TEST_FINISH")) {
        parseFinish(chosen, finish);
    }
    const int tunerFacade = finish == Finish::Black ? 2 : finish == Finish::Silver ? 3 : 1;
    for (const bool left : {false, true}) {
        SceneLayout cdLayout = layout;
        Scene3dConfig cdConfig = config;
        radio3d::FacadeLayout radioFacade;
        CHECK(radio3d::parseFacadeLayout(radio3d::builtInCompactLayoutJson(), tunerFacade, radioFacade,
                                          error));
        usbsurf::FacadeLayout usbFacade;
        CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInCompactLayoutJson(), usbFacade, error));
        if (left) {
            swapBlocks(cdLayout, cdConfig);
            radio3d::swapBlocks(radioFacade);
            usbsurf::swapBlocks(usbFacade);
        }
        cdConfig.finish = finish;
        applyFinishControls(cdLayout, cdConfig);
        usbsurf::applyFinishControls(usbFacade, finishName(finish));
        SceneRenderer cd(cdLayout, cdConfig);
        radio3d::RadioStyle radioStyle;
        radioStyle.finish = finish;
        radioStyle.textureDir = CDP_TEST_TEXTURES;
        radio3d::RadioRenderer tuner(radioFacade, radioStyle);
        usb3d::UsbStyle usbStyle;
        usbStyle.finish = finish;
        usbStyle.textureDir = CDP_TEST_TEXTURES;
        usb3d::UsbRenderer usb(usbFacade, usbStyle);
        FeetRenderer feet;
        if (!cd.create(Quality::High, error) || !tuner.create(Quality::High, error) ||
            !usb.create(Quality::High, error) ||
            !feet.create(config.format, playerDepth(config.sequence), error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        const Camera camera(config.camera, pile);
        int w = 0, h = 0;
        window.pixelSize(w, h);
        CHECK(w == 1920 && h == 1080);
        const Viewport viewport = Viewport::fit(w, h, pile);

        RadioScenario radioOff(1);
        radioOff.step(100);
        const webradio::RadioView dark = radioOff.ui->view();
        const cdpusb::UsbView standby;
        const ViewState off = darkCd(cdLayout);
        Animator resting(cdConfig, true, false);
        resting.update(off, "", 0);

        SequenceConfig sequence = config.sequence;
        sequence.format = pile;
        const std::vector<glm::vec3> footPoints = feet.points();
        const auto withFeet = [&](std::vector<glm::vec3> points) {
            points.insert(points.end(), footPoints.begin(), footPoints.end());
            return points;
        };
        const std::vector<glm::vec3> body =
            playerBoundingPoints(config.sequence, config.buttonShape.height, {});
        const auto stack = [&](float recoil, double now) {
            const float step = pileOffset(1, config.format) - pileOffset(0, config.format);
            std::vector<StackBox> boxes;
            boxes.push_back({pileOffset(0, config.format), withFeet(cd.boundingPoints()),
                             [&](const StackFrame& frame) {
                                 cd.renderInScene(off, resting, camera, frame, now);
                                 feet.draw(frame);
                             }});
            boxes.push_back({pileOffset(0, config.format) + step, withFeet(body),
                             [&](const StackFrame& frame) {
                                 tuner.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                                playerDepth(config.sequence),
                                                config.sequence.bodyColor,
                                                config.sequence.bodyRoughness);
                                 tuner.draw(dark, frame.viewProjection, frame.eye, frame.rotation,
                                            frame.pixelScale, now);
                                 feet.draw(frame);
                             }});
            boxes.push_back({pileOffset(0, config.format) + 2 * step, withFeet(body),
                             [&](const StackFrame& frame) {
                                 usb.drawBody(frame.viewProjection, frame.eye, frame.rotation,
                                              playerDepth(config.sequence),
                                              config.sequence.bodyColor,
                                              config.sequence.bodyRoughness);
                                 usb.draw(standby, frame.viewProjection, frame.eye, frame.rotation,
                                          frame.pixelScale, now);
                                 feet.draw(frame);
                             }});
            renderStack(sequence, recoil, 0.0f, boxes, camera, viewport, pile);
            return grab(window);
        };

        const char* hand = left ? "_gauche" : "_droite";
        const ImageData rest = stack(0.0f, 10);
        check(run, std::string("pile_repos") + hand, rest);
        // Les trois appareils sont visibles : un pixel clair dans chacune des trois bandes
        for (int index = 0; index < kPileCount; ++index) {
            const float middle = pileOffset(index, config.format) + config.format.height / 2;
            const int y = static_cast<int>(pile.height - middle);
            size_t bright = 0;
            for (int x = 0; x < w; ++x) {
                const uint8_t* p = rest.at(x, y);
                bright += p[0] + p[1] + p[2] > 120 ? 1 : 0;
            }
            CHECK(bright > static_cast<size_t>(w) / 4);
        }

        // Coût d'une image de la pile (EF-PILE-12) : appels de dessin des trois appareils et temps
        // par image, affichés ; les appels restent dans le budget de trois appareils seuls
        {
            const int calls = cd.stats().drawCalls + tuner.stats().drawCalls + usb.stats().drawCalls;
            const auto started = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; ++i) {
                stack(0.0f, 10);
            }
            const double ms = std::chrono::duration<double, std::milli>(
                                  std::chrono::steady_clock::now() - started).count() / 20;
            std::printf("pile au repos : %d appels, %.1f ms par image (lecture comprise)\n", calls, ms);
            CHECK(calls > 0 && calls <= 3 * 300);
        }

        // Séquence de changement de source : la pile recule et tourne, sans rien perdre de vue
        StackSequence arrival;
        arrival.configure(config.sequence);
        arrival.start(0);
        check(run, std::string("pile_recul") + hand, stack(arrival.recoil(450), 450));
        check(run, std::string("pile_pause") + hand, stack(arrival.recoil(1000), 1000));
        // Revenue au repos, l'image est celle du repos
        CHECK(difference(stack(0.0f, 3000), rest) <= run.maxDifference);
    }
    window.destroy();
    GlWindow::quit();
    return TEST_RESULT();
}
