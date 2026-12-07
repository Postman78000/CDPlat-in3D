// Égaliseur 31 bandes : réglages, filtre (gain mesuré à la fréquence centrale) et fichiers
#include "test_check.h"

#include "core/equalizer.h"
#include "core/platform_env.h"
#include "core/platform_paths.h"

#include <cmath>
#include <filesystem>
#include <vector>

using namespace cdp;

namespace {

constexpr double kPi = 3.14159265358979323846;

// Amplitude (efficace) d'un sinus de `hz` après filtrage, rapportée à l'entrée
double measure(EqualizerSettings& settings, double hz, unsigned rate) {
    Equalizer eq(settings);
    const size_t frames = rate;   // une seconde
    std::vector<float> data(frames * 2);
    for (size_t i = 0; i < frames; ++i) {
        const float v = 0.2f * static_cast<float>(std::sin(2 * kPi * hz * static_cast<double>(i) / rate));
        data[i * 2] = data[i * 2 + 1] = v;
    }
    eq.process(data.data(), frames, rate);
    double sum = 0;
    const size_t from = frames / 2;   // régime établi
    for (size_t i = from; i < frames; ++i) {
        sum += static_cast<double>(data[i * 2]) * data[i * 2];
    }
    return std::sqrt(sum / static_cast<double>(frames - from)) / (0.2 / std::sqrt(2.0));
}

double db(double ratio) { return 20 * std::log10(ratio); }

} // namespace

int main() {
    static_assert(kEqBands == 31);
    CHECK(eqBandLabel(0) == "20" && eqBandLabel(17) == "1k" && eqBandLabel(30) == "20k");
    CHECK(std::fabs(eqBandFrequency(17) - 1000) < 0.01);

    EqualizerSettings settings;
    CHECK(!settings.active());
    settings.setGain(3, 40);   // borné à +12 dB
    CHECK(settings.gain(3) == 12.0f);
    settings.setGain(3, -5.26f);   // arrondi à 0,5 dB
    CHECK(std::fabs(settings.gain(3) + 5.5f) < 0.001f);
    settings.reset();
    CHECK(!settings.active());

    // Bande 1 kHz à +9 dB : +9 dB à 1 kHz, presque rien à 100 Hz et 10 kHz
    settings.setGain(17, 9);
    CHECK(settings.active());
    CHECK(std::fabs(db(measure(settings, 1000, 44100)) - 9.0) < 0.3);
    CHECK(std::fabs(db(measure(settings, 100, 44100))) < 0.5);
    CHECK(std::fabs(db(measure(settings, 10000, 44100))) < 0.5);
    CHECK(std::fabs(db(measure(settings, 1000, 48000)) - 9.0) < 0.3);
    // Coupure de 12 dB
    settings.setGain(17, -12);
    CHECK(std::fabs(db(measure(settings, 1000, 44100)) + 12.0) < 0.4);
    // Interrupteur : sans effet audible quand l'égaliseur est coupé
    settings.setEnabled(false);
    CHECK(!settings.active());
    CHECK(std::fabs(db(measure(settings, 1000, 44100))) < 0.01);

    // 16 bits : mêmes résultats, sans dépassement
    settings.setEnabled(true);
    settings.setGain(17, 6);
    Equalizer eq(settings);
    std::vector<int16_t> pcm(44100 * 2);
    for (size_t i = 0; i < 44100; ++i) {
        pcm[i * 2] = pcm[i * 2 + 1] = static_cast<int16_t>(
            std::lround(8000 * std::sin(2 * kPi * 1000.0 * static_cast<double>(i) / 44100)));
    }
    eq.process(pcm.data(), 44100, 44100);
    int peak = 0;
    for (size_t i = 22050 * 2; i < pcm.size(); ++i) {
        peak = std::max(peak, std::abs(static_cast<int>(pcm[i])));
    }
    CHECK(std::fabs(20 * std::log10(peak / 8000.0) - 6.0) < 0.5);

    // Fichiers : écriture puis relecture, fichier invalide refusé
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "cdp_eq_test.json";
    settings.setGain(0, -3.5f);
    CHECK(settings.save(file));
    EqualizerSettings other;
    CHECK(other.load(file) && other.gain(0) == -3.5f && other.gain(17) == 6.0f && other.enabled());
    settings.setEnabled(false);
    CHECK(settings.save(file));
    CHECK(other.load(file) && !other.enabled());
    std::filesystem::remove(file);
    CHECK(!other.load(file));

    // Chaque appareil a ses réglages ; sans fichier, il reprend l'ancien fichier commun
    const std::filesystem::path state =
        std::filesystem::temp_directory_path() / "cdplat-test-eq-appareils";
    std::filesystem::remove_all(state);
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", cdp::pathToUtf8(state).c_str());
    EqualizerSettings shared;
    shared.setGain(3, 4.0f);
    CHECK(shared.save(state / "egaliseur.json"));
    for (const EqDevice device : {EqDevice::Cd, EqDevice::Tuner, EqDevice::Usb}) {
        syncEqualizerFromDisk(device);
        CHECK(equalizerSettings(device).gain(3) == 4.0f);
    }
    equalizerSettings(EqDevice::Tuner).setGain(3, -2.0f);
    CHECK(saveEqualizerToDisk(EqDevice::Tuner));
    for (const EqDevice device : {EqDevice::Cd, EqDevice::Tuner, EqDevice::Usb}) {
        syncEqualizerFromDisk(device);
    }
    CHECK(equalizerSettings(EqDevice::Tuner).gain(3) == -2.0f);
    CHECK(equalizerSettings(EqDevice::Cd).gain(3) == 4.0f);
    CHECK(equalizerSettings(EqDevice::Usb).gain(3) == 4.0f);

    // Courbe d'album : les réglages de l'utilisateur sont conservés, sa retouche est signalée
    EqualizerSettings& usb = equalizerSettings(EqDevice::Usb);
    int style = -2;
    beginAlbumCurve(eqStyleGains(2), 2);
    CHECK(albumCurve(style) && style == 2 && usb.gains() == eqStyleGains(2));
    EqGains edit{};
    CHECK(saveEqualizerToDisk(EqDevice::Usb) && !takeAlbumCurveEdit(edit));
    usb.setGain(0, 6.0f);
    CHECK(saveEqualizerToDisk(EqDevice::Usb));
    CHECK(takeAlbumCurveEdit(edit) && edit[0] == 6.0f && !takeAlbumCurveEdit(edit));
    CHECK(albumCurve(style) && style == -1);
    CHECK(other.load(equalizerFile(EqDevice::Usb)) && other.gain(3) == 4.0f);
    endAlbumCurve();
    CHECK(!albumCurve(style) && usb.gain(3) == 4.0f && usb.gain(0) == 0.0f);
    std::filesystem::remove_all(state);
    return TEST_RESULT();
}
