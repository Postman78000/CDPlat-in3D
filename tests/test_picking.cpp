// Caméra, contacts et gestes
#include "plugins/common/gles_core/ui_settings.h"
#include "gles_test_data.h"
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/interaction.h"

#include <cmath>

using namespace cdp3d;
using cdpui::UiInput;
using Type = cdpui::UiInput::Type;

namespace {

bool near(float a, float b, float tolerance = 0.01f) { return std::abs(a - b) <= tolerance; }

Point center(const Rect& r) { return {r.cx(), r.cy()}; }

ViewState idle() {
    ViewState view;
    return view;
}

} // namespace

int main() {
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readResources(), layout, config, error));

    Camera camera(config.camera);
    const float yaw = config.camera.parallaxYawDeg;
    const float pitch = config.camera.parallaxPitchDeg;
    const float angles[][2] = {{0, 0}, {yaw, pitch}, {-yaw, -pitch}, {yaw, -pitch}};

    for (const auto& angle : angles) {
        camera.setAngles(angle[0], angle[1]);
        // Le plan de la façade ne bouge jamais ; la matrice GL confirme la projection
        for (const Point p : {Point{0, 0}, Point{1024, 600}, Point{300, 470}}) {
            const Point on = camera.project(p, 0);
            CHECK(near(on.x, p.x) && near(on.y, p.y));
            for (const float z : {0.0f, 14.0f, -8.0f, 68.0f}) {
                const glm::vec4 clip =
                    camera.viewProjection() * glm::vec4(p.x, 600 - p.y, z, 1);
                const Point expected = camera.project(p, z);
                CHECK(near((clip.x / clip.w + 1) * 512, expected.x, 0.05f));
                CHECK(near((1 - clip.y / clip.w) * 300, expected.y, 0.05f));
                const Point back = camera.unproject(expected, z);
                CHECK(near(back.x, p.x) && near(back.y, p.y));
            }
        }

        const Interaction interaction(layout, config);
        const ViewState view = idle();
        for (const ButtonLayout& button : layout.buttons) {
            CHECK(interaction.hitTest(center(button.rect), view, camera) == button.name);
        }
        CHECK(interaction.hitTest(center(layout.coverFrame), view, camera) == "cover_art");
        CHECK(interaction.hitTest(center(layout.lcdTop), view, camera) == "lcd_top");
        CHECK(interaction.hitTest({700, 350}, view, camera) == "lcd_bottom");
        // Zones vides et bords
        CHECK(interaction.hitTest({10, 100}, view, camera).empty());
        CHECK(interaction.hitTest({352, 480}, view, camera).empty());   // entre deux boutons
        CHECK(interaction.hitTest({-20, 700}, view, camera).empty());
    }
    camera.setAngles(0, 0);

    // Curseur de volume : appui sur la rainure (10 au plus), poignée tenue, molette, veille
    {
        CHECK(layout.slider.present);
        Interaction interaction(layout, config);
        ViewState view;
        view.volumeEnabled = true;
        view.volume = 50;
        const VolumeSliderLayout& s = layout.slider;
        CHECK(interaction.hitTest(center(s.zone), view, camera) == "volume_slider");

        // Rainure, tout en haut : +10 seulement
        std::vector<UiInput> out;
        interaction.pointerDown(camera.project({s.groove.cx(), s.groove.y}, 9.0f), view, camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::Volume && out[0].index == 60);
        CHECK(interaction.pointerActive());
        interaction.pointerUp({0, 0}, view, camera, out);
        CHECK(!interaction.pointerActive());

        // Poignée tenue : le volume suit le geste, sans dépasser 0 et 100
        view.volume = 50;
        out.clear();
        const float knobY = volumeKnobCenterY(s, 50);
        const Point grab = camera.project({s.groove.cx(), knobY}, 9.0f);
        interaction.pointerDown(grab, view, camera, out);
        CHECK(out.empty() && interaction.sliderHeld());
        interaction.pointerMove(camera.project({s.groove.cx() + 60, knobY - s.groove.h * 0.2f}, 9.0f),
                                camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::Volume && out[0].index == 70);
        out.clear();
        interaction.pointerMove(camera.project({s.groove.cx(), knobY - 400}, 9.0f), camera, out);
        CHECK(out.size() == 1 && out[0].index == 100);
        out.clear();
        interaction.pointerMove(camera.project({s.groove.cx(), knobY + 400}, 9.0f), camera, out);
        CHECK(out.size() == 1 && out[0].index == 0);
        interaction.pointerCancel(out);
        CHECK(!interaction.sliderHeld() && !interaction.pointerActive());

        // Molette : vers le haut, le volume monte de 2
        out.clear();
        interaction.wheel(center(s.zone), -1, view, camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::VolumeStep && out[0].index == 2);
        out.clear();
        interaction.wheel(center(s.zone), 1, view, camera, out);
        CHECK(out.size() == 1 && out[0].index == -2);

        // En veille, le curseur ne répond pas
        view.volumeEnabled = false;
        out.clear();
        interaction.pointerDown(grab, view, camera, out);
        CHECK(out.empty() && !interaction.pointerActive());
        interaction.wheel(center(s.zone), 1, view, camera, out);
        CHECK(out.empty());
    }

    // Un bouton : appui et relâchement désignent le même widget
    {
        Interaction touch(layout, config);
        std::vector<UiInput> out;
        const Point play = center(layout.button("play")->rect);
        touch.pointerDown(play, idle(), camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::PointerDown && out[0].text == "play");
        CHECK(touch.pressed() == "play" && touch.pointerActive());
        touch.pointerDown(center(layout.button("stop")->rect), idle(), camera, out);
        CHECK(out.size() == 1);   // second contact ignoré
        touch.pointerUp({10, 10}, idle(), camera, out);   // relâché hors du bouton
        CHECK(out.size() == 2 && out[1].type == Type::PointerUp && out[1].text == "play");
        CHECK(touch.pressed().empty() && !touch.pointerActive());

        out.clear();
        touch.pointerDown(play, idle(), camera, out);
        touch.pointerCancel(out);
        CHECK(out.size() == 2 && out[1].type == Type::PointerCancel);
        out.clear();
        touch.pointerDown({10, 100}, idle(), camera, out);
        touch.pointerUp({10, 100}, idle(), camera, out);
        CHECK(out.empty());
    }

    // Liste Bluetooth : toucher une ligne, glisser, molette
    {
        Interaction touch(layout, config);
        ViewState view;
        view.btVisible = true;
        view.btSelected = 0;
        view.btItems = {{"A", false}, {"B", false}, {"C", false}, {"Annuler", false}};
        const std::vector<Rect>& lines = touch.popups().bt.lines;
        CHECK(lines.size() == 5 && touch.popups().bt.lineHeight == 48);
        // La sélection est au centre : la ligne 3 montre l'élément 1
        const Point row = camera.project(center(lines[3]), cdp3d::sceneConstants().popupZ);
        std::vector<UiInput> out;
        touch.pointerDown(row, view, camera, out);
        touch.pointerUp(row, view, camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::BtSelect && out[0].index == 1);

        // Les deux premières lignes sont vides
        out.clear();
        const Point empty = camera.project(center(lines[0]), cdp3d::sceneConstants().popupZ);
        touch.pointerDown(empty, view, camera, out);
        touch.pointerUp(empty, view, camera, out);
        CHECK(out.empty());

        // Glisser de deux lignes vers le haut : +2, sans sélection
        out.clear();
        const Point from = camera.project({500, 400}, cdp3d::sceneConstants().popupZ);
        const Point to = camera.project({500, 400 - 100}, cdp3d::sceneConstants().popupZ);
        touch.pointerDown(from, view, camera, out);
        touch.pointerMove(to, camera, out);
        touch.pointerUp(to, view, camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::BtScroll && out[0].index == 2);

        out.clear();
        touch.wheel(row, 1, view, camera, out);
        touch.wheel({10, 580}, 1, view, camera, out);
        CHECK(out.size() == 1 && out[0].type == Type::BtScroll && out[0].index == 1);

        // Hors du panneau, la façade reste active (comme en 2D)
        CHECK(touch.hitTest(center(layout.button("power")->rect), view, camera) == "power");
        // En attente de la liste, aucune sélection
        view.btLoading = true;
        out.clear();
        touch.pointerDown(row, view, camera, out);
        touch.pointerUp(row, view, camera, out);
        CHECK(out.empty());
    }

    // Pavé du code PIN : la touche agit au relâchement, si l'on reste dessus
    {
        Interaction touch(layout, config);
        ViewState view;
        view.pinVisible = true;
        const std::vector<PopupKey>& keys = touch.popups().pin.keys;
        CHECK(keys.size() == 12);
        for (const PopupKey& key : keys) {
            const Point at = camera.project(center(key.rect), cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight);
            CHECK(touch.hitTest(at, view, camera) == key.id);
            std::vector<UiInput> out;
            touch.pointerDown(at, view, camera, out);
            CHECK(out.empty() && touch.pressed() == key.id);
            touch.pointerUp(at, view, camera, out);
            CHECK(out.size() == 1 && out[0].type == Type::PinKey && out[0].text == key.label);
        }
        std::vector<UiInput> out;
        touch.pointerDown(camera.project(center(keys[0].rect), cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight), view,
                          camera, out);
        touch.pointerUp({5, 5}, view, camera, out);
        CHECK(out.empty());
    }

    // Apprentissage IR : VALIDER seulement quand une décision est possible
    {
        Interaction touch(layout, config);
        ViewState view;
        view.irVisible = true;
        const PopupKey& validate = touch.popups().ir.keys[0];
        const PopupKey& cancel = touch.popups().ir.keys[1];
        const Point ok = camera.project(center(validate.rect), cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight);
        const Point no = camera.project(center(cancel.rect), cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight);
        std::vector<UiInput> out;
        touch.pointerDown(ok, view, camera, out);
        touch.pointerUp(ok, view, camera, out);
        CHECK(out.empty());
        view.irDecision = true;
        touch.pointerDown(ok, view, camera, out);
        touch.pointerUp(ok, view, camera, out);
        touch.pointerDown(no, view, camera, out);
        touch.pointerUp(no, view, camera, out);
        CHECK(out.size() == 2 && out[0].type == Type::IrValidate &&
              out[1].type == Type::IrCancel);
    }

    // Fenêtre au rapport différent : scène centrée
    const Viewport wide = Viewport::fit(1920, 1080);
    CHECK(near(wide.scale, 1.8f) && near(wide.offsetX, 38.4f) && near(wide.offsetY, 0));
    const Point mapped = wide.toScene(960, 540);
    CHECK(near(mapped.x, 512) && near(mapped.y, 300));

    // Parallaxe : suit la souris, se fige pendant un appui
    {
        CameraConfig following = config.camera;
        following.parallax = true;   // la scène livrée la désactive
        Parallax parallax(following, true, false);
        parallax.update(0);
        parallax.mouseMoved({1024, 0});
        double now = 0;
        for (int i = 0; i < 200; ++i) {
            parallax.update(now += 16);
        }
        CHECK(near(parallax.yawDeg(), yaw) && near(parallax.pitchDeg(), pitch));
        CHECK(!parallax.update(now += 16));   // stabilisé : plus de rendu
        parallax.setPressed(true);
        for (int i = 0; i < 30; ++i) {
            parallax.update(now += 16);
        }
        CHECK(std::abs(parallax.yawDeg()) < 0.05f * yaw);
        Parallax disabled(config.camera, false, true);
        disabled.mouseMoved({1024, 0});
        disabled.update(0);
        CHECK(!disabled.update(1000) && disabled.yawDeg() == 0);
    }
    return TEST_RESULT();
}
