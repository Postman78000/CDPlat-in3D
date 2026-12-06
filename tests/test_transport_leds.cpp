// Voyants des boutons de transport (cahier §0.1, §0.2) : état piloté par le lecteur, clignotement
// de la pause à 1 Hz et 50 %, flash de 200 ms des touches Précédent / Suivant / Arrêt
#include "../core/transport_leds.h"
#include "test_check.h"

using cdp::TransportLeds;
using cdp::TransportState;

int main() {
    TransportLeds leds;
    const char* const all[] = {"previous", "play", "next", "stop"};

    // Arrêt, connexion / chargement : tout est éteint
    for (const TransportState state : {TransportState::Stopped, TransportState::Connecting}) {
        for (const char* name : all) {
            CHECK(leds.level(name, state, true, 1234) == 0.0f);
        }
    }
    // Appareil en veille : rien n'est allumé, même en lecture
    for (const char* name : all) {
        CHECK(leds.level(name, TransportState::Playing, false, 0) == 0.0f);
    }

    // Lecture : Lecture/Pause fixe, les autres éteints
    CHECK(leds.level("play", TransportState::Playing, true, 0) == 1.0f);
    CHECK(leds.level("play", TransportState::Playing, true, 777) == 1.0f);
    for (const char* name : {"previous", "next", "stop"}) {
        CHECK(leds.level(name, TransportState::Playing, true, 100) == 0.0f);
    }

    // Pause : clignotement à 1 Hz, 50 % allumé, et la façade est invitée à redessiner
    bool animated = false;
    CHECK(leds.level("play", TransportState::Paused, true, 0, &animated) == 1.0f && animated);
    CHECK(leds.level("play", TransportState::Paused, true, 499) == 1.0f);
    CHECK(leds.level("play", TransportState::Paused, true, 500) == 0.0f);
    CHECK(leds.level("play", TransportState::Paused, true, 999) == 0.0f);
    CHECK(leds.level("play", TransportState::Paused, true, 1000) == 1.0f);
    int lit = 0;
    for (int ms = 0; ms < 10000; ms += 10) {
        lit += leds.level("play", TransportState::Paused, true, ms) > 0.5f ? 1 : 0;
    }
    CHECK(lit == 500);   // 50 % du temps

    // Flash : 200 ms après l'appui, puis éteint ; Lecture/Pause n'est pas concernée
    leds.press("next", 5000);
    animated = false;
    CHECK(leds.level("next", TransportState::Playing, true, 5000, &animated) == 1.0f && animated);
    CHECK(leds.level("next", TransportState::Playing, true, 5199) == 1.0f);
    CHECK(leds.level("next", TransportState::Playing, true, 5200) == 0.0f);
    CHECK(leds.level("previous", TransportState::Playing, true, 5100) == 0.0f);
    leds.press("play", 6000);
    CHECK(leds.level("play", TransportState::Stopped, true, 6050) == 0.0f);
    // Le flash ne survit pas à la veille
    leds.press("stop", 7000);
    CHECK(leds.level("stop", TransportState::Stopped, false, 7050) == 0.0f);

    // Texte : actif plein, inactif atténué (§0.2)
    CHECK(cdp::labelAlpha(true) == 1.0f && cdp::labelAlpha(false) == 0.5f);
    CHECK(leds.active("play", TransportState::Playing, true, 0));
    CHECK(!leds.active("play", TransportState::Stopped, true, 0));
    return TEST_RESULT();
}
