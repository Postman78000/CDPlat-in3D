#include "anim.h"

#include <algorithm>
#include <cmath>

namespace cdp3d {

namespace {
constexpr float kPi = 3.14159265358979f;
}

float easeCubicOut(float t) {
    const float u = 1.0f - std::clamp(t, 0.0f, 1.0f);
    return 1.0f - u * u * u;
}

float easeCubicInOut(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    if (t < 0.5f) {
        return 4.0f * t * t * t;
    }
    const float u = -2.0f * t + 2.0f;
    return 1.0f - u * u * u / 2.0f;
}

float easeSpring(float t, float overshoot) {
    if (t <= 0.0f) {
        return 0.0f;
    }
    if (t >= 1.0f) {
        return 1.0f;
    }
    // L'enveloppe est retombée à exp(-6) à la fin de l'animation
    constexpr float decay = 6.0f;
    if (overshoot <= 0.001f) {
        return 1.0f - std::exp(-decay * t) * (1.0f + decay * t);
    }
    const float logValue = std::log(std::min(overshoot, 0.9f));
    const float zeta = -logValue / std::sqrt(kPi * kPi + logValue * logValue);
    const float natural = decay / zeta;
    const float damped = natural * std::sqrt(1.0f - zeta * zeta);
    return 1.0f - std::exp(-decay * t) *
                      (std::cos(damped * t) + decay / damped * std::sin(damped * t));
}

void Tween::to(float target, double nowMs, float durationMs, Curve curve, float overshoot) {
    if (target == to_) {
        return;
    }
    from_ = value(nowMs);
    to_ = target;
    start_ = nowMs;
    duration_ = durationMs;
    curve_ = curve;
    overshoot_ = overshoot;
    if (duration_ <= 0) {
        from_ = target;
    }
}

void Tween::set(float v) {
    from_ = to_ = v;
    duration_ = 0;
}

float Tween::value(double nowMs) const {
    if (!active(nowMs)) {
        return to_;
    }
    float t = std::clamp(static_cast<float>((nowMs - start_) / duration_), 0.0f, 1.0f);
    switch (curve_) {
        case Curve::CubicOut:   t = easeCubicOut(t); break;
        case Curve::CubicInOut: t = easeCubicInOut(t); break;
        case Curve::Spring:     t = easeSpring(t, overshoot_); break;
        case Curve::Linear:     break;
    }
    return from_ + (to_ - from_) * t;
}

} // namespace cdp3d
