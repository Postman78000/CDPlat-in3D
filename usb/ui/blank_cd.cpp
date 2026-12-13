#include "blank_cd.h"

#include <algorithm>
#include <cmath>
#include <mutex>

namespace cdpusb {

namespace {

constexpr float kPi = 3.14159265358979f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

struct Colour {
    float r, g, b;
};

Colour mix(Colour a, Colour b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

Colour grey(float v) { return {v, v, v}; }

// Fond du boîtier : plateau noir, cadre légèrement plus clair, charnière striée à gauche
Colour caseBack(float x, float y, float side) {
    const float u = x / side, v = y / side;
    Colour c = grey(14.0f + 7.0f * (1.0f - v) - 6.0f * std::hypot(u - 0.5f, v - 0.5f));
    const float edge = std::min(std::min(x, side - x), std::min(y, side - y));
    if (edge < 11.0f) {
        c = grey(26.0f + (edge > 3.5f && edge < 5.0f ? 22.0f : 0.0f));
    }
    if (x < 34.0f && edge >= 11.0f) {
        const bool rib = std::fmod(y, 6.0f) < 3.0f;
        c = grey(rib ? 30.0f : 19.0f);
    }
    return c;
}

// Teinte irisée d'un CD : arc-en-ciel selon l'angle et le rayon
Colour rainbow(float hue) {
    const float t = 2.0f * kPi * hue;
    return {127.5f + 127.5f * std::cos(t), 127.5f + 127.5f * std::cos(t - 2.0944f),
            127.5f + 127.5f * std::cos(t - 4.1888f)};
}

std::shared_ptr<const CoverImage> makeBlankCd() {
    auto image = std::make_shared<CoverImage>();
    const int side = kBlankCdSide;
    const float s = static_cast<float>(side);
    image->width = side;
    image->height = side;
    image->rgba.resize(static_cast<size_t>(side) * side * 4);
    const float cx = s * 0.527f, cy = s * 0.5f;
    const float radius = s * 0.442f;
    const float hole = s * 0.043f, clear = s * 0.11f, mirror = s * 0.14f;
    for (int py = 0; py < side; ++py) {
        for (int px = 0; px < side; ++px) {
            const float x = px + 0.5f, y = py + 0.5f;
            Colour c = caseBack(x, y, s);
            // Ombre douce du disque sur le plateau, décalée vers le bas à droite
            const float shadowDistance = std::hypot(x - cx - 5.0f, y - cy - 7.0f);
            c = mix(c, grey(3.0f), 0.65f * clamp01((radius + 12.0f - shadowDistance) / 14.0f));
            const float dx = x - cx, dy = y - cy;
            const float r = std::hypot(dx, dy);
            const float angle = std::atan2(dy, dx);
            // Moyeu du plateau (rosace) visible par le trou central
            if (r < hole + 1.0f) {
                const bool tooth = std::fmod(angle + kPi, 2.0f * kPi / 12.0f) < 0.26f;
                c = grey(r > hole * 0.62f && tooth ? 52.0f : 28.0f);
            }
            Colour disc = c;
            if (r >= hole && r < clear) {
                // Anneau transparent, avec sa nervure d'empilage
                const bool ridge = std::abs(r - s * 0.082f) < 1.6f;
                disc = mix(c, grey(ridge ? 150.0f : 118.0f), ridge ? 0.7f : 0.45f);
            } else if (r >= clear && r < mirror) {
                disc = grey(214.0f + 22.0f * std::cos(2.0f * angle - 0.7f));
            } else if (r >= mirror) {
                // Surface gravable argentée, reflet en papillon et irisation
                const float sheen = 0.5f + 0.5f * std::cos(2.0f * angle - 0.7f);
                Colour silver = grey(168.0f + 52.0f * sheen + 10.0f * (r / radius));
                const Colour iris = rainbow(angle / (2.0f * kPi) * 2.0f + r / (s * 0.35f));
                disc = mix(silver, iris, 0.10f + 0.16f * sheen);
                if (r > radius - 2.5f) {
                    disc = grey(140.0f);                   // tranche
                }
            }
            const float inside = clamp01(radius + 0.5f - r) * clamp01(r - hole + 0.5f);
            c = mix(c, disc, inside);
            // Reflet du couvercle : bande diagonale très légère
            const float band = (x + y) / (2.0f * s) - 0.28f;
            const float gloss = 12.0f * std::exp(-band * band / 0.004f);
            uint8_t* out = &image->rgba[(static_cast<size_t>(py) * side + px) * 4];
            out[0] = static_cast<uint8_t>(std::clamp(c.r + gloss, 0.0f, 255.0f));
            out[1] = static_cast<uint8_t>(std::clamp(c.g + gloss, 0.0f, 255.0f));
            out[2] = static_cast<uint8_t>(std::clamp(c.b + gloss, 0.0f, 255.0f));
            out[3] = 255;
        }
    }
    return image;
}

} // namespace

std::shared_ptr<const CoverImage> blankCdImage() {
    static std::once_flag once;
    static std::shared_ptr<const CoverImage> image;
    std::call_once(once, [] { image = makeBlankCd(); });
    return image;
}

} // namespace cdpusb
