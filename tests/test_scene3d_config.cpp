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

    // Dix boutons, dont la touche muet et les deux touches de bascule (USB puis tuner), à gauche du tiroir
    CHECK(layout.buttons.size() == 10);
    CHECK(layout.button("usb") != nullptr);
    CHECK(layout.button("usb")->rect.x == 26 && layout.button("usb")->rect.y == 62);
    CHECK(layout.button("tuner") != nullptr);
    CHECK(layout.button("tuner")->rect.x == 26 && layout.button("tuner")->rect.y == 110);
    CHECK(layout.button("play") != nullptr);
    CHECK(layout.button("play")->rect.x == 304 && layout.button("play")->rect.y == 470);
    CHECK(layout.lcdFrame.w == 677 && layout.lcdFrame.h == 284);
    CHECK(layout.msg2.x == 350 && layout.msg2.y == 233);
    CHECK(layout.equalizerColumns == 16 && layout.equalizerRows == 12);
    CHECK(layout.btLines.size() == 5);

    // Sans scene3d : valeurs par défaut du cahier des charges
    Scene3dConfig defaults;
    CHECK(parseSceneResources("{}", layout, defaults, error));
    CHECK(defaults.camera.fovDeg == 20 && defaults.camera.pitchDeg == 4);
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
