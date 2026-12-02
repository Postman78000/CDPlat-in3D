#include "spectrum.h"

#include <algorithm>
#include <cmath>

namespace cdpusb {

void SpectrumTap::push(const float* stereo, size_t frames) noexcept {
    size_t at = written_.load(std::memory_order_relaxed);
    for (size_t i = 0; i < frames; ++i) {
        data_[at & (kSize - 1)] = 0.5f * (stereo[i * 2] + stereo[i * 2 + 1]);
        ++at;
    }
    written_.store(at, std::memory_order_release);
}

void SpectrumTap::latest(float* out, size_t count) const noexcept {
    count = std::min(count, kSize);
    const size_t end = written_.load(std::memory_order_acquire);
    for (size_t i = 0; i < count; ++i) {
        const size_t back = count - i;     // i-ième des `count` derniers
        out[i] = back <= end ? data_[(end - back) & (kSize - 1)] : 0.0f;
    }
}

void fft(std::vector<float>& re, std::vector<float>& im) {
    const size_t n = re.size();
    // Permutation par inversion de bits
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = -6.283185307179586 / static_cast<double>(len);
        const float wr = static_cast<float>(std::cos(angle));
        const float wi = static_cast<float>(std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            float cr = 1.0f, ci = 0.0f;
            for (size_t k = 0; k < len / 2; ++k) {
                const size_t a = i + k, b = i + k + len / 2;
                const float tr = re[b] * cr - im[b] * ci;
                const float ti = re[b] * ci + im[b] * cr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
                const float next = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = next;
            }
        }
    }
}

std::vector<int> analyzeSpectrum(const float* samples, unsigned rate, int bands, int rows) {
    std::vector<int> levels(static_cast<size_t>(std::max(bands, 0)), 0);
    if (bands <= 0 || rows <= 0 || rate == 0) {
        return levels;
    }
    constexpr size_t n = kSpectrumPoints;
    std::vector<float> re(n), im(n, 0.0f);
    double windowSum = 0;
    for (size_t i = 0; i < n; ++i) {
        const double hann =
            0.5 - 0.5 * std::cos(6.283185307179586 * static_cast<double>(i) / static_cast<double>(n - 1));
        re[i] = static_cast<float>(samples[i] * hann);
        windowSum += hann;
    }
    fft(re, im);

    const double binHz = static_cast<double>(rate) / static_cast<double>(n);
    const double low = 50.0;
    const double high = std::min(16000.0, rate * 0.45);
    const double ratio = std::pow(high / low, 1.0 / bands);
    // Niveaux de -72 à -12 dBFS, avec une pente de 3 dB par octave pour que les aigus,
    // moins chargés, restent visibles
    constexpr double kFloorDb = -72.0, kCeilDb = -12.0;
    for (int b = 0; b < bands; ++b) {
        const double from = low * std::pow(ratio, b);
        const double to = from * ratio;
        const size_t first =
            std::clamp<size_t>(static_cast<size_t>(std::floor(from / binHz)), 1, n / 2 - 1);
        const size_t last =
            std::clamp<size_t>(static_cast<size_t>(std::ceil(to / binHz)), first + 1, n / 2);
        double peak = 0;
        for (size_t k = first; k < last; ++k) {
            peak = std::max(peak, std::hypot(re[k], im[k]) * 2.0 / windowSum);
        }
        const double centre = std::sqrt(from * to);
        const double db = 20.0 * std::log10(std::max(peak, 1e-9)) + 3.0 * std::log2(centre / 1000.0);
        const double t = std::clamp((db - kFloorDb) / (kCeilDb - kFloorDb), 0.0, 1.0);
        levels[static_cast<size_t>(b)] = static_cast<int>(std::lround(t * rows));
    }
    return levels;
}

} // namespace cdpusb
