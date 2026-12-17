#pragma once

// Curseur de volume du lecteur de CD en 2D : mêmes gestes qu'en 3D (appui sur la
// rainure de 10 au plus, poignée tenue, molette de 2). La page ne transmet que des
// positions de la scène ; les valeurs sont calculées ici, jamais en JavaScript.

#include "slider_geometry.h"
#include "ui_controller.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace cdpui {

class VolumeGesture {
public:
    static constexpr int kGrooveStep = 10;
    static constexpr int kWheelStep = 2;

    explicit VolumeGesture(SliderGeometry geometry) : g_(geometry) {}

    bool held() const { return held_; }

    // volume : valeur affichée ; enabled : faux en veille, le curseur ne répond pas
    void down(float x, float y, int volume, bool enabled, std::vector<UiInput>& out) {
        held_ = false;
        if (!g_.present || !enabled || !g_.inZone(x, y)) {
            return;
        }
        const bool onKnob = std::abs(y - g_.knobCenterY(volume)) <= g_.knobH / 2 &&
                            std::abs(x - g_.grooveCenterX()) <= g_.knobW / 2;
        int value = volume;
        if (!onKnob) {
            const int wanted = g_.volumeFromTravel(100, y - g_.knobCenterY(100));
            value = std::clamp(volume + std::clamp(wanted - volume, -kGrooveStep, kGrooveStep), 0, 100);
            out.push_back(UiInput{UiInput::Type::Volume, "", value, false});
        }
        held_ = true;
        startY_ = y;
        startVolume_ = value;
        last_ = value;
    }

    // Le contact reste saisi, même hors de la zone ; au-delà de la course, 0 ou 100
    void move(float y, std::vector<UiInput>& out) {
        if (!held_) {
            return;
        }
        const int value = g_.volumeFromTravel(startVolume_, y - startY_);
        if (value != last_) {
            last_ = value;
            out.push_back(UiInput{UiInput::Type::Volume, "", value, false});
        }
    }

    void release() { held_ = false; }

    // direction > 0 : vers le bas, le volume baisse
    void wheel(float x, float y, int direction, bool enabled, std::vector<UiInput>& out) const {
        if (!g_.present || !enabled || direction == 0 || !(g_.inZone(x, y) || g_.inMute(x, y))) {
            return;
        }
        out.push_back(UiInput{UiInput::Type::VolumeStep, "", direction > 0 ? -kWheelStep : kWheelStep,
                              false});
    }

private:
    SliderGeometry g_;
    bool held_{false};
    float startY_{0};
    int startVolume_{0};
    int last_{0};
};

} // namespace cdpui
