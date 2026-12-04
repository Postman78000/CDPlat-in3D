// Balistique des VU-mètres et mesure du niveau
#include "test_check.h"

#include "core/level_meter.h"
#include "radio/ui/vu_ballistics.h"

#include <cmath>
#include <cstdio>
#include <vector>

using webradio::VuNeedle;

namespace {

// Réponse à un échelon de 0 VU, affichée toutes les `frame` secondes
void response(double frame, double& time99, double& peak, double& atEnd) {
    VuNeedle needle;
    time99 = -1;
    peak = 0;
    for (double t = frame; t <= 1.5 + 1e-9; t += frame) {
        needle.advance(0.0, frame);
        peak = std::max(peak, needle.amplitude());
        if (time99 < 0 && needle.amplitude() >= 0.99) {
            time99 = t;
        }
    }
    atEnd = needle.amplitude();
}

} // namespace

int main() {
    double time99 = 0, peak = 0, atEnd = 0;
    response(VuNeedle::step(), time99, peak, atEnd);
    std::printf("99 %% en %.0f ms, depassement %.2f %%\n", time99 * 1000, (peak - 1) * 100);
    CHECK(time99 >= 0.270 && time99 <= 0.330);
    CHECK(peak - 1 >= 0.010 && peak - 1 <= 0.015);
    CHECK(std::abs(atEnd - 1) < 0.001);

    // Indépendance de la cadence d'affichage : même position au même instant
    std::vector<double> reference;
    for (const double frame : {1.0 / 120, 1.0 / 60, 1.0 / 30, 1.0 / 20, 0.0071}) {
        VuNeedle needle;
        double elapsed = 0;
        while (elapsed + frame <= 0.2 + 1e-9) {
            needle.advance(0.0, frame);
            elapsed += frame;
        }
        needle.advance(0.0, 0.2 - elapsed);
        reference.push_back(needle.amplitude());
    }
    for (const double value : reference) {
        CHECK(std::abs(value - reference.front()) < 0.02);
    }

    // Retour à la butée au silence, et bornes de l'affichage
    VuNeedle needle;
    CHECK(needle.db() == -20);
    for (int i = 0; i < 100; ++i) {
        needle.advance(12.0, 0.016);
    }
    CHECK(needle.db() == 3);
    needle.advance(-120, 0.05);
    CHECK(needle.db() > -20 && needle.moving());
    for (int i = 0; i < 100; ++i) {
        needle.advance(-120, 0.016);
    }
    CHECK(needle.db() == -20 && !needle.moving());

    // Aiguille d'accord : première position sans mouvement, puis 99 % en 250 ms
    // sans dépassement, quelle que soit la cadence
    for (const double frame : {1.0 / 120, 1.0 / 60, 1.0 / 25}) {
        webradio::DialNeedle dial;
        dial.advance(0.2, 1.0);
        CHECK(dial.position() == 0.2);
        double elapsed = 0, reached = -1, highest = 0;
        while (elapsed < 1.0) {
            dial.advance(0.8, frame);
            elapsed += frame;
            highest = std::max(highest, dial.position());
            if (reached < 0 && dial.position() >= 0.2 + 0.99 * 0.6) {
                reached = elapsed;
            }
        }
        CHECK(reached >= 0.23 && reached <= 0.28 + frame);
        CHECK(highest <= 0.8 + 1e-9 && dial.position() == 0.8);
    }

    // Niveau efficace : sinusoïde pleine échelle à gauche (-3 dB), silence à
    // droite
    std::vector<int16_t> samples(2 * 4410, 0);
    for (int i = 0; i < 4410; ++i) {
        samples[2 * i] = static_cast<int16_t>(32767 * std::sin(2 * 3.14159265358979 * 1000 * i / 44100.0));
    }
    LevelMeter meter;
    CHECK(meter.dbfs(0) == LevelMeter::kSilenceDb);
    meter.push(samples.data(), 4410);
    CHECK(std::abs(meter.dbfs(0) + 3.01) < 0.05);
    CHECK(meter.dbfs(1) == LevelMeter::kSilenceDb);
    meter.push(samples.data(), 0);
    CHECK(meter.dbfs(0) < -2);
    meter.reset();
    CHECK(meter.dbfs(0) == LevelMeter::kSilenceDb);
    return TEST_RESULT();
}
