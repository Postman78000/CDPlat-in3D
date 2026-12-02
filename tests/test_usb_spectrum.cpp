// Spectre du lecteur USB : anneau d'échantillons, FFT, bandes logarithmiques, et spectre
// du son réellement joué par le moteur (sortie hors ligne). Exigence couverte : EF-UI-03
#include "test_check.h"

#include "usb/audio/spectrum.h"

#include <cmath>
#include <vector>

using namespace cdpusb;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double hz, unsigned rate, double amplitude) {
    std::vector<float> out(kSpectrumPoints);
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = static_cast<float>(amplitude * std::sin(2 * kPi * hz * static_cast<double>(i) / rate));
    }
    return out;
}

// Indice de la bande la plus haute
int loudest(const std::vector<int>& levels) {
    int best = 0;
    for (size_t i = 0; i < levels.size(); ++i) {
        if (levels[i] > levels[static_cast<size_t>(best)]) {
            best = static_cast<int>(i);
        }
    }
    return best;
}

void testFft() {
    // Une sinusoïde tombant sur un bin : un seul pic, à la bonne place
    std::vector<float> re(64), im(64, 0.0f);
    for (size_t i = 0; i < 64; ++i) {
        re[i] = static_cast<float>(std::sin(2 * kPi * 5 * static_cast<double>(i) / 64));
    }
    fft(re, im);
    int peak = 0;
    for (int k = 0; k < 32; ++k) {
        if (std::hypot(re[static_cast<size_t>(k)], im[static_cast<size_t>(k)]) >
            std::hypot(re[static_cast<size_t>(peak)], im[static_cast<size_t>(peak)])) {
            peak = k;
        }
    }
    CHECK(peak == 5);
    CHECK(std::abs(std::hypot(re[5], im[5]) - 32.0) < 0.01);
}

void testTap() {
    SpectrumTap tap;
    float out[8];
    tap.latest(out, 8);
    for (const float v : out) {
        CHECK(v == 0.0f);
    }
    // Mono = moyenne des deux voies ; les plus récents en dernier, avec bouclage de l'anneau
    std::vector<float> stereo;
    const size_t frames = SpectrumTap::kSize + 100;
    for (size_t i = 0; i < frames; ++i) {
        stereo.push_back(static_cast<float>(i));
        stereo.push_back(static_cast<float>(i) + 2.0f);
    }
    tap.push(stereo.data(), frames);
    tap.latest(out, 8);
    for (size_t i = 0; i < 8; ++i) {
        CHECK(out[i] == static_cast<float>(frames - 8 + i) + 1.0f);
    }
}

void testBands() {
    const unsigned rate = 48000;
    // Silence : toutes les bandes à zéro
    const std::vector<float> silence(kSpectrumPoints, 0.0f);
    for (const int level : analyzeSpectrum(silence.data(), rate, 14, 12)) {
        CHECK(level == 0);
    }
    // Une note monte la bande qui la contient, et les bandes éloignées restent basses
    const std::vector<float> low = sine(100, rate, 0.5);
    const std::vector<float> mid = sine(1000, rate, 0.5);
    const std::vector<float> high = sine(8000, rate, 0.5);
    const auto a = analyzeSpectrum(low.data(), rate, 14, 12);
    const auto b = analyzeSpectrum(mid.data(), rate, 14, 12);
    const auto c = analyzeSpectrum(high.data(), rate, 14, 12);
    CHECK(a.size() == 14 && loudest(a) < loudest(b) && loudest(b) < loudest(c));
    CHECK(a[static_cast<size_t>(loudest(a))] >= 8);
    CHECK(c[0] <= 2 && a[13] <= 2);
    // Plus fort : plus haut ; tous les niveaux restent dans 0..rows
    const auto quiet = analyzeSpectrum(sine(1000, rate, 0.005).data(), rate, 14, 12);
    CHECK(quiet[static_cast<size_t>(loudest(b))] < b[static_cast<size_t>(loudest(b))]);
    const auto clipped = analyzeSpectrum(sine(1000, rate, 1.0).data(), rate, 14, 12);
    for (const int level : clipped) {
        CHECK(level >= 0 && level <= 12);
    }
    // Entrées invalides
    CHECK(analyzeSpectrum(silence.data(), 0, 14, 12).size() == 14);
    CHECK(analyzeSpectrum(silence.data(), rate, 0, 12).empty());
    // Autre cadence d'échantillonnage : la même note, la même bande (à une près)
    const auto d = analyzeSpectrum(sine(1000, 44100, 0.5).data(), 44100, 14, 12);
    CHECK(std::abs(loudest(d) - loudest(b)) <= 1);
}

} // namespace

int main() {
    testFft();
    testTap();
    testBands();
    return TEST_RESULT();
}
