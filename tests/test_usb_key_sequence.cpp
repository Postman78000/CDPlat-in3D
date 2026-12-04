// Séquences d'insertion et de retrait de la clé : durées, phases, positions, saut à
// l'état final. Exigences couvertes : EF-ANI-03 à 07
#include "test_check.h"

#include "usb/surface/key_sequence.h"
#include "usb/surface/usb_layout.h"

#include <algorithm>
#include <cmath>

using namespace usbsurf;

namespace {

// Les valeurs viennent du pack (appareils/usb/standard.json), le code n'en porte aucune
KeySequenceConfig packConfig() {
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInLayoutJson(), layout, error));
    return layout.sequence;
}

bool near(float a, float b, float tolerance = 1e-3f) { return std::fabs(a - b) <= tolerance; }

KeySequence make(KeyMotion motion, double at = 0) {
    KeySequence sequence;
    sequence.configure(packConfig());
    sequence.start(motion, at);
    return sequence;
}

void testDurations() {
    KeySequence s = make(KeyMotion::Insert);
    CHECK(near(static_cast<float>(s.durationMs(KeyMotion::Insert)), 2400.0f));      // §10
    CHECK(near(static_cast<float>(s.durationMs(KeyMotion::Remove)), 2100.0f));      // 0,6+0,3+0,4+0,8
    CHECK(s.running(0));
    CHECK(s.running(2399));
    CHECK(!s.running(2400));
}

void testInsertionPhases() {
    const KeySequence s = make(KeyMotion::Insert);
    CHECK(s.phase(100) == KeyPhase::Recoil);
    CHECK(s.phase(700) == KeyPhase::Appear);
    CHECK(s.phase(900) == KeyPhase::Approach);
    CHECK(s.phase(1250) == KeyPhase::Approach);
    CHECK(s.phase(1350) == KeyPhase::Insert);
    CHECK(s.phase(1599) == KeyPhase::Insert);
    CHECK(s.phase(1700) == KeyPhase::Return);
    CHECK(s.phase(2500) == KeyPhase::Idle);
    CHECK(!s.pose(100).visible);                       // la clé n'est pas encore là
    CHECK(near(s.recoil(0), 0.0f));
    CHECK(near(s.recoil(600), 1.0f));
    CHECK(near(s.recoil(1500), 1.0f));                 // tenu pendant la clé
    CHECK(near(s.recoil(1599), 1.0f));
    CHECK(s.returning(2000));
    CHECK(near(s.recoil(2400), 0.0f));
    // L'appareil ne recule jamais de façon décroissante pendant le recul
    float previous = 0;
    for (double t = 0; t <= 600; t += 20) {
        const float value = s.recoil(t);
        CHECK(value >= previous - 1e-6f);
        previous = value;
    }
}

void testInsertionKey() {
    const KeySequence s = make(KeyMotion::Insert);
    // Apparition en fondu à 120 mm
    KeyPose p = s.pose(600 + 100);
    CHECK(p.visible);
    CHECK(near(p.alpha, 0.5f));
    CHECK(near(p.distanceMm, 120.0f));
    // Fin de l'approche : à 5 mm de l'entrée, alignée sur l'axe du port
    p = s.pose(600 + 200 + 500 - 1);
    CHECK(near(p.distanceMm, 5.0f, 0.1f));
    CHECK(near(p.arcMm, 0.0f, 0.1f));
    // Le début de l'insertion est à 5 mm ; elle va jusqu'à 16,5 mm plus loin, puis 0,5 mm de
    // dépassement
    p = s.pose(1300);
    CHECK(near(p.distanceMm, 5.0f, 0.01f));
    float deepest = 100;
    float last = s.pose(1300).distanceMm;
    for (double t = 1301; t < 1600; t += 1) {
        const float d = s.pose(t).distanceMm;
        deepest = std::min(deepest, d);
        CHECK(std::fabs(d - last) < 0.5f);   // jamais de saut
        last = d;
    }
    CHECK(near(deepest, -12.0f, 0.05f));               // 11,5 + 0,5 mm
    // Après le « clic » : 11,5 mm dans le port, jour de 0,5 mm (connecteur de 12 mm)
    p = s.pose(1700);
    CHECK(p.ledOn);
    p = s.pose(2000);
    CHECK(near(p.distanceMm, -11.5f));
    CHECK(near(packConfig().connectorLengthMm + p.distanceMm, 0.5f));
    CHECK(near(static_cast<float>(s.clickAtMs()), 600 + 200 + 500 + 240.0f));
    // Fin : la clé reste en place
    p = s.pose(5000);
    CHECK(p.visible);
    CHECK(near(p.distanceMm, -11.5f));
}

void testRemoval() {
    const KeySequence s = make(KeyMotion::Remove);
    CHECK(s.phase(100) == KeyPhase::Recoil);
    CHECK(s.phase(700) == KeyPhase::Extract);
    CHECK(s.phase(1000) == KeyPhase::Away);
    CHECK(s.phase(1400) == KeyPhase::Return);
    CHECK(s.pose(100).visible);                        // la clé est en place pendant le recul
    CHECK(near(s.pose(100).distanceMm, -11.5f));
    CHECK(near(s.pose(900 - 1).distanceMm, 0.0f, 0.1f));   // extraite de 11,5 mm
    KeyPose away = s.pose(1000 + 200);
    CHECK(away.alpha < 1.0f && away.alpha > 0.0f);     // fondu
    CHECK(away.distanceMm > 0 && away.distanceMm < 120.0f);
    CHECK(near(s.pose(1300 - 1).distanceMm, 120.0f, 1.5f));
    CHECK(!s.pose(1500).visible);                      // disparue pendant le retour
    CHECK(!s.pose(9000).visible);
    CHECK(s.clickAtMs() < 0);                          // pas de clic au retrait
}

void testFinish() {
    KeySequence s = make(KeyMotion::Insert, 5000);
    CHECK(s.running(5500));
    s.finish();                                        // un contact termine la séquence
    CHECK(!s.running(5500));
    CHECK(s.phase(5500) == KeyPhase::Idle);
    CHECK(near(s.recoil(5500), 0.0f));
    CHECK(s.pose(5500).visible);                       // état final : clé insérée
    s.start(KeyMotion::Remove, 6000);
    s.finish();
    CHECK(!s.pose(6100).visible);                      // état final : sans clé
    // Sans séquence : le repos dépend de l'appelant
    KeySequence idle;
    CHECK(!idle.running(0));
    CHECK(idle.restPose(true).visible);
    CHECK(!idle.restPose(false).visible);
}

void testSetting() {
    // La mise en page intégrée donne les valeurs du cahier des charges
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInLayoutJson(), layout, error));
    const KeySequenceConfig defaults = packConfig();
    CHECK(near(layout.sequence.recoilMs, defaults.recoilMs));
    CHECK(near(layout.sequence.yawDeg, -25.0f));
    CHECK(near(layout.sequence.pitchDeg, 10.0f));
    CHECK(near(layout.sequence.insertDepthMm, 11.5f));
    // Un connecteur plus large que le port est refusé
    std::string bad = builtInLayoutJson();
    const size_t at = bad.find("\"connecteur_largeur_mm\": 12");
    CHECK(at != std::string::npos);
    bad.replace(at, std::string("\"connecteur_largeur_mm\": 12").size(), "\"connecteur_largeur_mm\": 13");
    FacadeLayout wide;
    CHECK(!parseFacadeLayout(bad, wide, error));
    // L'échelle : 1024 unités pour 150 mm
    CHECK(near(kUnitsPerMm * 12.5f, 85.3f, 0.1f));     // le port fait 85 unités de large
}

// Suivi de la clé de la vue (EF-ANI-05 à 07)
void testShow() {
    KeyShow show;
    show.configure(packConfig());
    // Une clé arrive, l'appareil étant affiché et en marche : insertion, clic une seule fois
    CHECK(!show.update(0, true, "A", "CLE A", true));
    CHECK(show.running(100));
    CHECK(show.shown());
    CHECK(show.name() == "CLE A");
    int clicks = 0;
    for (double t = 0; t < 2400; t += 16) {
        clicks += show.update(t, true, "A", "CLE A", true) ? 1 : 0;
    }
    CHECK(clicks == 1);
    CHECK(!show.running(2400));
    CHECK(show.pose(2500).visible);
    // Renommée : même clé, pas de séquence
    CHECK(!show.update(2600, true, "A", "NOUVEAU", true));
    CHECK(!show.running(2700));
    CHECK(show.name() == "NOUVEAU");
    // Remplacée par B : le retrait d'abord, l'insertion de B à la fin
    show.update(3000, true, "B", "CLE B", true);
    CHECK(show.running(3100));
    CHECK(!show.shown());
    CHECK(show.pose(3100).visible);                    // A est encore là
    show.update(3500, true, "B", "CLE B", true);        // attend la fin du retrait
    CHECK(!show.shown());
    show.update(3000 + 2100 + 1, true, "B", "CLE B", true);
    CHECK(show.running(5200) && show.shown() && show.name() == "CLE B");
    // Seul le dernier état compte : B part pendant son insertion, puis revient et repart
    // avant la fin du retrait : aucune insertion de plus
    show.update(5300, false, "", "", true);             // attend
    show.update(5400, true, "C", "CLE C", true);        // attend
    show.update(5500, false, "", "", true);             // attend
    const double end = 5100 + 2400;
    show.update(end + 1, false, "", "", true);          // retrait de B
    CHECK(show.running(end + 100));
    CHECK(!show.shown());
    show.update(end + 1 + 2100 + 1, false, "", "", true);
    CHECK(!show.running(end + 2300));                  // rien à montrer de plus
    CHECK(!show.pose(end + 2300).visible);
}

void testShowSkipAndSilent() {
    KeyShow show;
    show.configure(packConfig());
    CHECK(!show.skip(0));                              // sans séquence : le contact n'est pas consommé
    show.update(0, true, "A", "CLE A", true);
    CHECK(show.skip(500));                             // un contact termine la séquence et est consommé
    CHECK(!show.running(500));
    CHECK(show.pose(500).visible);
    CHECK(!show.skip(600));                            // le contact suivant agit normalement
    // Sans animation (veille, appareil masqué, mouvements réduits) : l'état suit sans séquence
    KeyShow quiet;
    quiet.configure(packConfig());
    CHECK(!quiet.update(0, true, "A", "CLE A", false));
    CHECK(!quiet.running(10));
    CHECK(quiet.shown() && quiet.pose(10).visible);
    CHECK(!quiet.update(100, false, "", "", false));
    CHECK(!quiet.shown() && !quiet.pose(110).visible);
    // Un changement d'appareil termine la séquence sans attendre
    KeyShow moving;
    moving.configure(packConfig());
    moving.update(0, true, "A", "CLE A", true);
    moving.settle();
    CHECK(!moving.running(50));
    CHECK(moving.pose(50).visible);
}

} // namespace

int main() {
    testDurations();
    testInsertionPhases();
    testInsertionKey();
    testRemoval();
    testFinish();
    testSetting();
    testShow();
    testShowSkipAndSilent();
    return TEST_RESULT();
}
