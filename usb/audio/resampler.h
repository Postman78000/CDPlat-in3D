#pragma once

// Changement de fréquence d'un son stéréo flottant. Le même rééchantillonneur
// sert aux pistes successives de même fréquence : leur jonction est alors
// continue. Il est vidé puis reconfiguré quand la fréquence change (EF-PLY-06)

#include <cstddef>
#include <vector>

struct SwrContext;

namespace cdpusb {

class Resampler {
public:
    Resampler() = default;
    ~Resampler();
    Resampler(const Resampler&) = delete;
    Resampler& operator=(const Resampler&) = delete;

    int inputRate() const { return inputRate_; }
    // Ajoute à `out` la fin du son précédent si la configuration change
    bool configure(int inputRate, int outputRate, std::vector<float>& out);
    bool process(const float* stereo, size_t frames, std::vector<float>& out);
    // Dernières trames retenues par le filtre ; à reconfigurer ensuite
    void flush(std::vector<float>& out);
    // Abandonne le son retenu (déplacement dans la piste)
    void reset();
    // Trames de sortie encore dues pour ce qui a déjà été donné
    size_t delayFrames() const;

private:
    SwrContext* context_{nullptr};
    int inputRate_{0};
    int outputRate_{0};
};

} // namespace cdpusb
