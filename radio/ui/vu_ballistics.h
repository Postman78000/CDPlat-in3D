#pragma once

// Balistique des VU-mètres (§4.4) : système du second ordre atteignant 99 % de
// la déviation en 300 ms avec 1,25 % de dépassement, à pas fixe de 1/120 s,
// indépendant de la cadence d'affichage

#include "radio/ui/instruments.h"

#include <algorithm>
#include <cmath>

namespace webradio {

class VuNeedle {
public:
    // Réglages du pack (appareils/tuner/scene.json, section « instruments »)
    static double step() { return instrumentSettings().vuStep; }
    static double minDb() { return instrumentSettings().vuMinDb; }
    static double maxDb() { return instrumentSettings().vuMaxDb; }

    // Avance de `seconds` vers le niveau visé, en VU (0 = référence). Un niveau
    // très bas ramène l'aiguille à sa butée
    void advance(double targetVu, double seconds) {
        // Le système porte sur l'amplitude, comme un galvanomètre
        const double target = targetVu <= -90 ? 0.0 : std::pow(10.0, std::min(targetVu, 12.0) / 20.0);
        pending_ += std::clamp(seconds, 0.0, 1.0);
        while (pending_ >= step() - 1e-9) {
            pending_ -= step();
            integrate(target);
        }
    }
    double amplitude() const { return position_; }
    // Position affichée, bornée aux graduations
    double db() const {
        return position_ > 1e-4 ? std::clamp(20.0 * std::log10(position_), minDb(), maxDb())
                                : minDb();
    }
    bool moving() const { return std::abs(speed_) > 1e-4; }

private:
    // Solution exacte de l'oscillateur amorti sur un pas à consigne constante :
    // aucune erreur d'intégration
    void integrate(double target) {
        const InstrumentSettings& set = instrumentSettings();
        const double stepSeconds = set.vuStep;
        const double decay = set.vuDamping * set.vuPulsation;
        const double damped = set.vuPulsation * std::sqrt(1.0 - set.vuDamping * set.vuDamping);
        const double offset = position_ - target;
        const double other = (speed_ + decay * offset) / damped;
        const double envelope = std::exp(-decay * stepSeconds);
        const double c = std::cos(damped * stepSeconds);
        const double s = std::sin(damped * stepSeconds);
        position_ = target + envelope * (offset * c + other * s);
        speed_ = envelope * ((other * damped - decay * offset) * c -
                             (offset * damped + decay * other) * s);
    }

    double position_{0};
    double speed_{0};
    double pending_{0};
};

// Aiguille d'accord du cadran (§4.5) : poursuite à amortissement critique, 99 %
// du chemin en 250 ms
class DialNeedle {
public:

    // Sans mouvement, à la première position connue
    void place(double position) {
        position_ = position;
        speed_ = 0;
        placed_ = true;
    }
    void advance(double target, double seconds) {
        if (!placed_) {
            place(target);
            return;
        }
        const double kPulsation = instrumentSettings().dialPulsation;
        const double t = std::clamp(seconds, 0.0, 1.0);
        // Solution exacte sur le pas : aucune dépendance à la cadence
        const double offset = position_ - target;
        const double slope = speed_ + kPulsation * offset;
        const double decay = std::exp(-kPulsation * t);
        position_ = target + (offset + slope * t) * decay;
        speed_ = (speed_ - kPulsation * slope * t) * decay;
        if (std::abs(position_ - target) < 1e-4 && std::abs(speed_) < 1e-3) {
            position_ = target;
            speed_ = 0;
        }
    }
    bool placed() const { return placed_; }
    double position() const { return position_; }

private:
    double position_{0};
    double speed_{0};
    bool placed_{false};
};

} // namespace webradio
