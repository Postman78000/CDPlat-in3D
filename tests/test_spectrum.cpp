#include "../core/spectrum_lcd_adapter.h"
#include "test_check.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

int main() {
    CHECK(SpectrumLCDAdapter::dbToDisplayLevel(-70.0f, 12) == 0);
    CHECK(SpectrumLCDAdapter::dbToDisplayLevel(-120.0f, 12) == 0);
    CHECK(SpectrumLCDAdapter::dbToDisplayLevel(-25.0f, 12) == 12);
    CHECK(SpectrumLCDAdapter::dbToDisplayLevel(0.0f, 12) == 12);

    int previous = 0;
    for (float db = -80.0f; db <= 0.0f; db += 0.5f) {
        const int level = SpectrumLCDAdapter::dbToDisplayLevel(db, 12);
        CHECK(level >= previous && level <= 12);
        previous = level;
    }

    // Un son grave (50 Hz, sans composante continue) allume la première barre
    for (const size_t bands : {size_t(14), size_t(16)}) {
        SpectrumLCDAdapter live(bands, false, 1, 12);
        live.start();
        std::vector<int16_t> tone(588 * 2);
        int first = 0;
        long frame = 0;
        for (int block = 0; block < 100; ++block) {
            for (size_t i = 0; i < 588; ++i, ++frame) {
                const double phase = 2.0 * 3.14159265358979323846 * 50.0 * frame / 44100.0;
                const auto sample = static_cast<int16_t>(8000.0 * std::sin(phase));
                tone[2 * i] = sample;
                tone[2 * i + 1] = sample;
            }
            live.push_audio_samples(tone.data(), 588);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            first = std::max(first, live.getLevels().front());
        }
        live.stop();
        std::printf("50 Hz, %zu bandes : premiere barre au niveau %d/12\n", bands, first);
        CHECK(first >= 8);
    }

    // Analyseur arrêté : tous les niveaux à zéro
    SpectrumLCDAdapter adapter(14, false, 5, 12);
    const std::vector<int> levels = adapter.getLevels();
    CHECK(levels.size() == 14);
    for (int level : levels) {
        CHECK(level == 0);
    }
    return TEST_RESULT();
}
