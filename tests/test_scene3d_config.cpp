// Mise en page et section scene3d de ressources.json
#include "gles_test_data.h"
#include "test_check.h"

#include <cmath>

using namespace cdp3d;

int main() {
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readResources(), layout, config, error));

    // Onze boutons, dont la touche muet, les deux touches de bascule (USB puis tuner) à gauche du tiroir et la touche EQ
    CHECK(layout.buttons.size() == 12);   // et la touche CD du sélecteur de source
    CHECK(layout.button("usb") != nullptr);
    CHECK(layout.button("usb")->rect.x == 26 && layout.button("usb")->rect.y == 36);
    CHECK(layout.button("tuner") != nullptr);
    CHECK(layout.button("tuner")->rect.x == 26 && layout.button("tuner")->rect.y == 74);
    CHECK(layout.button("play") != nullptr);
    CHECK(layout.button("play")->rect.x == 357 && layout.button("play")->rect.y == 435);
    CHECK(layout.lcdFrame.w == 552 && layout.lcdFrame.h == 202);
    CHECK(layout.msg2.x == 360 && layout.msg2.y == 237);
    CHECK(layout.equalizerColumns == 16 && layout.equalizerRows == 9);
    CHECK(layout.btLines.size() == 5);

    // Sans scene3d : valeurs par défaut du cahier des charges
    Scene3dConfig defaults;
    CHECK(parseSceneResources("{}", layout, defaults, error));
    CHECK(defaults.camera.fovDeg == 10 && defaults.camera.pitchDeg == 4);
    CHECK(defaults.buttonShape.height == 14 && defaults.buttonShape.travel == 8);
    CHECK(defaults.animations.pressMs == 70 && defaults.animations.releaseMs == 160);
    CHECK(defaults.quality == "auto");
    CHECK(defaults.style("play").icon == "play");

    // Valeurs personnalisées et bornes
    const char* custom = R"({"scene3d": {
        "camera": {"fov_deg": 500, "parallax": false},
        "quality": "low",
        "materials": {"facade": {"color": [255, 0, 0], "brush": "concentric"}},
        "buttons": {"power": {"icon": "stop", "led_on": [0, 255, 0]}},
        "animations": {"press_ms": 120},
        "equalizer": {"decay_ms": 300}}})";
    Scene3dConfig changed;
    CHECK(parseSceneResources(custom, layout, changed, error));
    CHECK(changed.camera.fovDeg == 60);          // borné
    CHECK(!changed.camera.parallax);
    CHECK(changed.quality == "low");
    CHECK(changed.facade.concentric && std::abs(changed.facade.color.r - 1.0f) < 1e-6f);
    CHECK(changed.style("power").icon == "stop" && changed.style("power").ledOn.g == 1.0f);
    CHECK(changed.animations.pressMs == 120 && changed.animations.releaseMs == 160);
    CHECK(changed.equalizerDecayMs == 300);

    // Erreurs : signalées, et la configuration précédente est conservée
    for (const char* bad : {"pas du json", "[1, 2]", R"({"scene3d": 3})",
                            R"({"scene3d": {"camera": {"fov_deg": "large"}}})",
                            R"({"scene3d": {"materials": {"facade": {"brush": "zigzag"}}}})",
                            R"({"scene3d": {"materials": {"facade": {"color": [1]}}}})"}) {
        error.clear();
        CHECK(!parseSceneResources(bad, layout, changed, error));
        CHECK(!error.empty());
        CHECK(changed.quality == "low");
    }
    return TEST_RESULT();
}
