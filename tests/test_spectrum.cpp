#include "../core/spectrum_lcd_adapter.h"
#include "test_check.h"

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

    // Analyseur arrêté : tous les niveaux à zéro
    SpectrumLCDAdapter adapter(14, false, 5, 12);
    const std::vector<int> levels = adapter.getLevels();
    CHECK(levels.size() == 14);
    for (int level : levels) {
        CHECK(level == 0);
    }
    return TEST_RESULT();
}
