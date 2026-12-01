#pragma once

// Interpolations basées sur le temps (millisecondes). Toute animation est
// interruptible : une nouvelle cible repart de la valeur courante.

namespace cdp3d {

enum class Curve { Linear, CubicOut, CubicInOut, Spring };

// Courbes sur t dans [0, 1] ; toutes valent 0 en 0 et 1 en 1
float easeCubicOut(float t);
float easeCubicInOut(float t);
// Ressort amorti dont le premier dépassement vaut `overshoot` (0 : critique)
float easeSpring(float t, float overshoot);

class Tween {
public:
    explicit Tween(float initial = 0.0f) : from_(initial), to_(initial) {}

    // Sans effet si la cible ne change pas. Durée nulle : saut immédiat.
    void to(float target, double nowMs, float durationMs, Curve curve = Curve::CubicOut,
            float overshoot = 0.0f);
    // Fixe la valeur sans animation
    void set(float value);
    float value(double nowMs) const;
    bool active(double nowMs) const { return duration_ > 0 && nowMs < start_ + duration_; }
    float target() const { return to_; }

private:
    float from_;
    float to_;
    double start_{0};
    float duration_{0};
    Curve curve_{Curve::CubicOut};
    float overshoot_{0};
};

} // namespace cdp3d
