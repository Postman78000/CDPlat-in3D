#pragma once

// Spectre du son réellement joué (EF-UI-03). Le fil audio dépose ses échantillons, avant
// volume, dans un anneau sans verrou ; le fil de l'interface en tire un spectre en bandes
// de fréquences, par une FFT de 1024 points. Aucune dépendance (pas de FFTW)

#include <array>
#include <atomic>
#include <cstddef>
#include <vector>

namespace cdpusb {

// Anneau d'échantillons mono. Un seul écrivain (fil audio), un seul lecteur ; une lecture
// concurrente d'une zone en cours d'écriture ne donne qu'un spectre légèrement faussé
class SpectrumTap {
public:
    static constexpr size_t kSize = 8192;    // puissance de 2

    // Trames stéréo entrelacées ; ne bloque jamais
    void push(const float* stereo, size_t frames) noexcept;
    // Copie les `count` derniers échantillons (zéros s'il y en a moins) ; count <= kSize
    void latest(float* out, size_t count) const noexcept;

private:
    std::array<float, kSize> data_{};
    std::atomic<size_t> written_{0};
};

constexpr size_t kSpectrumPoints = 1024;

// Niveaux entiers de 0 à `rows` pour `bands` bandes réparties en échelle logarithmique,
// de 50 Hz à 16 kHz. `samples` : kSpectrumPoints échantillons mono à `rate` Hz
std::vector<int> analyzeSpectrum(const float* samples, unsigned rate, int bands, int rows);

// FFT complexe en place (n puissance de 2), exposée pour les tests
void fft(std::vector<float>& re, std::vector<float>& im);

} // namespace cdpusb
