// Interpolations et animations déduites du modèle de vue
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/animator.h"

#include <cmath>

using namespace cdp3d;

namespace {
bool near(float a, float b, float tolerance = 0.001f) { return std::abs(a - b) <= tolerance; }
}

int main() {
    CHECK(easeCubicOut(0) == 0 && easeCubicOut(1) == 1);
    CHECK(near(easeCubicInOut(0.5f), 0.5f));
    CHECK(easeSpring(0, 0.08f) == 0 && easeSpring(1, 0.08f) == 1);
    float peak = 0;
    for (int i = 0; i <= 1000; ++i) {
        const float v = easeSpring(i / 1000.0f, 0.08f);
        peak = std::max(peak, v);
        CHECK(easeSpring(i / 1000.0f, 0) <= 1.0001f);   // critique : sans dépassement
    }
    CHECK(near(peak, 1.08f, 0.005f));
    CHECK(near(easeSpring(0.999f, 0.08f), 1.0f, 0.01f));   // stabilisé à la fin

    Tween tween;
    tween.to(10, 1000, 100, Curve::Linear);
    CHECK(tween.value(1000) == 0 && near(tween.value(1050), 5) && tween.value(2000) == 10);
    CHECK(tween.active(1050) && !tween.active(1100));
    // Interruption : repart de la valeur courante
    tween.to(0, 1050, 100, Curve::Linear);
    CHECK(near(tween.value(1050), 5) && near(tween.value(1100), 2.5f));
    // Même cible : sans effet ; durée nulle : saut
    tween.to(0, 1100, 100000, Curve::Linear);
    CHECK(tween.value(1150) == 0);
    tween.to(7, 1200, 0);
    CHECK(tween.value(1200) == 7 && !tween.active(1200));

    Scene3dConfig config;
    SceneLayout baseLayout;
    std::string baseError;
    CHECK(loadSceneBase(baseLayout, config, baseError));
    ViewState view;
    view.buttons["play"] = {false, true, false};
    view.buttons["bluetooth"] = {false, true, false};
    view.buttons["power"] = {false, true, false};
    Animator animator(config, false, true);
    animator.update(view, "", 0);
    CHECK(!animator.active(1));
    CHECK(animator.button("play", 1).press == 0);

    // Enfoncement en 70 ms, retour avec dépassement, puis repos
    animator.update(view, "play", 100);
    CHECK(animator.button("play", 135).press > 0.5f);
    CHECK(near(animator.button("play", 171).press, 1));
    animator.update(view, "", 200);
    float lowest = 1;
    for (double t = 200; t <= 360; t += 2) {
        lowest = std::min(lowest, animator.button("play", t).press);
    }
    CHECK(lowest < -0.03f && lowest > -0.12f);
    CHECK(animator.button("play", 361).press == 0 && !animator.active(361));

    // Appui long Bluetooth : anneau après un court délai, complet en 3 s
    animator.update(view, "bluetooth", 1000);
    CHECK(animator.button("bluetooth", 1100).ring == 0);
    CHECK(near(animator.button("bluetooth", 2500).ring, 0.5f));
    CHECK(animator.button("bluetooth", 4500).ring == 1);
    CHECK(animator.active(2500));
    animator.update(view, "", 4600);
    CHECK(animator.button("bluetooth", 4700).ring == 0);

    // Mise sous tension : rétroéclairage en 400 ms, balayage en 300 ms
    view.power = true;
    view.buttons["power"].on = true;
    animator.update(view, "", 5000);
    CHECK(animator.backlight(5000) == 0 && animator.eqSweep(5000) == 0);
    CHECK(near(animator.eqSweep(5150), 0.5f));
    CHECK(animator.backlight(5401) == 1 && animator.eqSweep(5301) == 1);
    CHECK(near(animator.button("power", 5200).led, 1));

    // Extinction : atténuation sur 5 s et voyant pulsé à 1 Hz
    view.power = false;
    view.powerOffCountdownMs = 5000;
    view.buttons["power"].on = false;
    animator.update(view, "", 6000);
    CHECK(near(animator.backlight(8500), 0.5f));
    animator.update(view, "", 6500);
    CHECK(near(animator.button("power", 6500).led, 1) &&
          near(animator.button("power", 7000).led, 0));
    CHECK(animator.active(9000));
    view.powerOffCountdownMs = 0;
    animator.update(view, "", 11100);
    CHECK(animator.backlight(11600) == 0 && !animator.active(11600));

    // Popup : 180 ms à l'ouverture, 120 ms à la fermeture, façade assombrie
    view.btVisible = true;
    view.btSelected = 0;
    animator.update(view, "", 12000);
    CHECK(animator.btOpen(12000) == 0 && animator.btOpen(12181) == 1);
    CHECK(near(animator.dim(12181), 0.5f));
    view.btSelected = 2;
    animator.update(view, "", 12300);
    CHECK(animator.selection(12300) == 0 && animator.selection(12401) == 2);
    view.btVisible = false;
    animator.update(view, "", 13000);
    CHECK(animator.btOpen(13060) > 0 && animator.btOpen(13121) == 0);

    // Pochette : rotation d'une image à l'autre, l'image change à mi-course
    animator.coverChanged(true, 14000);
    CHECK(animator.coverAngle(14200) == 0);      // première pochette : fondu
    view.coverVisible = true;
    animator.update(view, "", 14500);
    animator.coverChanged(true, 15000);
    CHECK(animator.coverAngle(15100) > 0 && !animator.coverShowsNew(15100));
    CHECK(animator.coverAngle(15300) < 0 && animator.coverShowsNew(15300));
    CHECK(animator.coverAngle(15401) == 0);

    // Mouvements réduits : seul l'enfoncement reste animé
    Animator reduced(config, true, true);
    ViewState quiet;
    quiet.buttons["play"] = {false, true, false};
    reduced.update(quiet, "", 0);
    quiet.btVisible = true;
    quiet.power = true;
    quiet.buttons["play"].on = true;
    reduced.update(quiet, "play", 100);
    CHECK(reduced.btOpen(100) == 1 && reduced.backlight(100) == 1);
    CHECK(reduced.button("play", 100).led == 1 && reduced.eqSweep(100) == 1);
    CHECK(reduced.button("play", 135).press > 0 && reduced.button("play", 135).press < 1);

    // Bouton désactivé : course réduite de moitié
    quiet.buttons["play"].enabled = false;
    reduced.update(quiet, "", 200);
    CHECK(reduced.button("play", 200).travel == 0.5f);
    return TEST_RESULT();
}
