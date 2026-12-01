// Choix et dégradation du niveau de qualité
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/quality.h"

using namespace cdp3d;

int main() {
    CHECK(qualityForRenderer("VC4 V3D 2.1") == Quality::Low);            // Raspberry Pi 3
    CHECK(qualityForRenderer("Mali400") == Quality::Low);                // Orange Pi PC (lima)
    CHECK(qualityForRenderer("Mali-400 MP") == Quality::Low);
    CHECK(qualityForRenderer("V3D 4.2") == Quality::Medium);             // Raspberry Pi 4
    CHECK(qualityForRenderer("V3D 7.1.7") == Quality::Medium);           // Raspberry Pi 5
    CHECK(qualityForRenderer("PowerVR B-Series BXM-4-64") == Quality::Medium);
    CHECK(qualityForRenderer("ANGLE (NVIDIA, GeForce RTX Direct3D11)") == Quality::High);
    CHECK(qualityForRenderer("Mesa Intel(R) UHD Graphics 620") == Quality::High);

    CHECK(isSoftwareRenderer("llvmpipe (LLVM 19.1.7, 256 bits)"));
    CHECK(isSoftwareRenderer("softpipe"));
    CHECK(isSoftwareRenderer("ANGLE (Google, Vulkan (SwiftShader Device))"));
    CHECK(isSoftwareRenderer("ANGLE (Microsoft, Microsoft Basic Render Driver Direct3D11)"));
    CHECK(!isSoftwareRenderer("VC4 V3D 2.1"));

    Quality parsed = Quality::High;
    CHECK(parseQuality("low", parsed) && parsed == Quality::Low);
    CHECK(parseQuality("medium", parsed) && parsed == Quality::Medium);
    CHECK(!parseQuality("auto", parsed) && parsed == Quality::Medium);
    CHECK(!parseQuality("", parsed));

    CHECK(percentile({}, 0.5) == 0);
    CHECK(percentile({3, 1, 2}, 0.5) == 2);
    CHECK(percentile({1, 2, 3, 4, 5, 6, 7, 8, 9, 10}, 0.95) == 10);

    // Images rapides : aucune dégradation
    QualityMonitor monitor;
    double now = 0;
    bool downgraded = false;
    for (int i = 0; i < 900; ++i) {
        downgraded = monitor.addFrame(now += 16.7, 16.7) || downgraded;
    }
    CHECK(!downgraded);

    // Lentes pendant 5 s : une dégradation, pas avant
    monitor.reset();
    double firstAt = 0;
    const double start = now;
    int count = 0;
    for (int i = 0; i < 400 && count == 0; ++i) {
        if (monitor.addFrame(now += 30, 30)) {
            ++count;
            firstAt = now - start;
        }
    }
    CHECK(count == 1 && firstAt >= 5000 && firstAt < 6500);

    // Un arrêt du rendu remet la fenêtre courante à zéro ; une période rapide
    // interrompt la série lente
    QualityMonitor interrupted;
    now = 0;
    downgraded = false;
    for (int period = 0; period < 3; ++period) {
        for (int i = 0; i < 100; ++i) {          // 3 s lentes
            downgraded = interrupted.addFrame(now += 30, 30) || downgraded;
        }
        for (int i = 0; i < 130; ++i) {          // 2 s rapides
            downgraded = interrupted.addFrame(now += 16, 16) || downgraded;
        }
    }
    CHECK(!downgraded);
    return TEST_RESULT();
}
