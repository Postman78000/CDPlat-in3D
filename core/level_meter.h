#pragma once

// Niveau efficace par canal du PCM envoyé à la sortie (bibliothèque commune
// cdp_audio). Alimenté par le fil audio, lu par l'interface

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

class LevelMeter {
public:
    static constexpr double kSilenceDb = -120.0;

    // Échantillons stéréo entrelacés : niveau du dernier bloc
    void push(const int16_t* samples, size_t frames) {
        if (frames == 0) {
            return;
        }
        double sums[2] = {0, 0};
        for (size_t i = 0; i < frames; ++i) {
            for (int c = 0; c < 2; ++c) {
                const double value = samples[2 * i + c] / 32768.0;
                sums[c] += value * value;
            }
        }
        for (int c = 0; c < 2; ++c) {
            db_[c].store(decibels(std::sqrt(sums[c] / static_cast<double>(frames))));
        }
    }
    // Même mesure sur des échantillons flottants (-1 à 1)
    void push(const float* samples, size_t frames) {
        if (frames == 0) {
            return;
        }
        double sums[2] = {0, 0};
        for (size_t i = 0; i < frames; ++i) {
            for (int c = 0; c < 2; ++c) {
                sums[c] += static_cast<double>(samples[2 * i + c]) * samples[2 * i + c];
            }
        }
        for (int c = 0; c < 2; ++c) {
            db_[c].store(decibels(std::sqrt(sums[c] / static_cast<double>(frames))));
        }
    }
    void reset() {
        db_[0].store(kSilenceDb);
        db_[1].store(kSilenceDb);
    }
    // dBFS (0 : pleine échelle) ; canal 0 gauche, 1 droit
    double dbfs(int channel) const { return db_[channel & 1].load(); }

    static double decibels(double amplitude) {
        return amplitude > 1e-6 ? std::max(kSilenceDb, 20.0 * std::log10(amplitude))
                                : kSilenceDb;
    }

private:
    std::atomic<double> db_[2] = {{kSilenceDb}, {kSilenceDb}};
};
