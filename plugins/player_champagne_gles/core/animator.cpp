#include "core/transport_leds.h"
#include "plugins/common/gles_core/ui_settings.h"
#include "animator.h"

#include <algorithm>
#include <cmath>

namespace cdp3d {

namespace {
constexpr float kPi = 3.14159265358979f;
// L'anneau n'apparaît pas pour un appui bref
}

Animator::Animator(const Scene3dConfig& config, bool reduceMotion, bool coverFlip)
    : config_(config.animations), reduceMotion_(reduceMotion), coverFlip_(coverFlip) {
    sequence_.configure(config.sequence, config.tray.enabled);
}

void Animator::updatePress(Tween& tween, bool held, double nowMs) const {
    // L'enfoncement reste animé même avec les mouvements réduits (§4.3)
    if (held) {
        tween.to(1, nowMs, config_.pressMs, Curve::CubicOut);
    } else {
        tween.to(0, nowMs, config_.releaseMs, Curve::Spring, config_.releaseOvershoot);
    }
}

void Animator::update(const ViewState& view, const std::string& pressed, double nowMs) {
    for (const auto& item : view.buttons) {
        const std::string& name = item.first;
        const ButtonState& state = item.second;
        ButtonAnim& anim = buttons_[name];
        const bool held = pressed == name;
        if (held && !anim.held) {
            anim.heldSince = nowMs;
        }
        anim.held = held;
        updatePress(anim.press, held, nowMs);
        anim.travel = state.enabled ? 1.0f : 0.5f;
        anim.blinkWave = state.blinking && name == "play" && state.enabled;

        const float led = state.on ? 1.0f : 0.0f;
        const float enabled = state.enabled ? 1.0f : 0.0f;
        if (!anim.initialised) {
            anim.led.set(led);
            anim.enabled.set(enabled);
            anim.initialised = true;
        } else {
            // Clignotement Bluetooth : fondu court. Extinction : décroissance
            const float ms = state.blinking ? config_.blinkMs
                             : state.on     ? config_.ledMs
                                            : config_.ledDecayMs;
            anim.led.to(led, nowMs, duration(ms), Curve::CubicOut);
            anim.enabled.to(enabled, nowMs, duration(config_.ledDecayMs));
        }
    }

    // Touches des popups
    if (pressed.find(':') != std::string::npos) {
        keys_[pressed];
    }
    for (auto& key : keys_) {
        updatePress(key.second, key.first == pressed, nowMs);
    }

    if (first_) {
        power_.set(view.power ? 1.0f : 0.0f);
        coverVisible_.set(view.coverVisible ? 1.0f : 0.0f);
        bt_.set(view.btVisible ? 1.0f : 0.0f);
        pin_.set(view.pinVisible ? 1.0f : 0.0f);
        ir_.set(view.irVisible ? 1.0f : 0.0f);
        lcdOpacity_.set(view.lcdHidden ? 0.0f : 1.0f);
        selection_.set(static_cast<float>(view.btSelected));
        power_on_ = view.power;
        first_ = false;
    }

    // Mise sous tension et compte à rebours d'extinction
    nowCountdown_ = nowMs;
    if (view.powerOffCountdownMs > 0 && !view.power) {
        if (countdownStart_ < 0) {
            countdownStart_ = nowMs;
            power_.set(0);
        }
    } else {
        countdownStart_ = -1;
        power_.to(view.power ? 1.0f : 0.0f, nowMs, duration(config_.powerOnMs));
    }
    if (view.power && !power_on_ && !reduceMotion_) {
        eqSweep_.set(0);
        eqSweep_.to(1, nowMs, config_.eqSweepMs, Curve::Linear);
    }
    power_on_ = view.power;
    sequence_.update(view.power, !reduceMotion_, nowMs, hasCover_);

    // La pochette n'apparaît dans son cadre qu'après l'animation de démarrage
    const bool coverShown = view.coverVisible && !sequence_.holding();
    coverVisible_.to(coverShown ? 1.0f : 0.0f, nowMs, duration(config_.powerOnMs));
    lcdOpacity_.to(view.lcdHidden ? 0.0f : 1.0f, nowMs, duration(config_.lcdFadeMs));

    const auto popup = [&](Tween& tween, bool visible) {
        tween.to(visible ? 1.0f : 0.0f, nowMs,
                 duration(visible ? config_.popupOpenMs : config_.popupCloseMs),
                 Curve::CubicOut);
    };
    const bool btOpening = view.btVisible && bt_.target() == 0.0f;
    popup(bt_, view.btVisible);
    popup(pin_, view.pinVisible);
    popup(ir_, view.irVisible);

    if (view.btVisible) {
        if (btOpening || view.btLoading) {
            selection_.set(static_cast<float>(view.btSelected));
        } else {
            selection_.to(static_cast<float>(view.btSelected), nowMs,
                          duration(config_.selectionMs));
        }
    }
}

void Animator::coverChanged(bool hasCover, double nowMs) {
    // Rotation seulement d'une pochette vers une autre, à l'écran
    coverTurning_ = hasCover && hasCover_;
    hasCover_ = hasCover;
    cover_.set(0);
    cover_.to(1, nowMs, duration(coverFlip_ ? config_.coverMs : config_.coverFadeMs),
              Curve::CubicInOut);
}

ButtonVisual Animator::button(const std::string& name, double nowMs) const {
    ButtonVisual visual;
    const auto it = buttons_.find(name);
    if (it == buttons_.end()) {
        return visual;
    }
    const ButtonAnim& anim = it->second;
    visual.press = anim.press.value(nowMs);
    visual.led = anim.led.value(nowMs);
    visual.travel = anim.travel;
    visual.enabled = anim.enabled.value(nowMs);
    if (name == "bluetooth" && anim.held && visual.enabled > 0.5f && !reduceMotion_) {
        const double held = nowMs - anim.heldSince;
        if (held > cdp3d::sceneConstants().ringDelayMs) {
            visual.ring = static_cast<float>(std::min(1.0, held / config_.longPressMs));
        }
    }
    // Lecture/Pause en pause : clignotement franc (allumé / éteint), sans fondu
    if (anim.blinkWave) {
        visual.led = cdp::transportBlinkLevel(nowMs);
    }
    // Voyant marche/arrêt pulsé à 1 Hz pendant le compte à rebours
    if (name == "power" && countdownStart_ >= 0 && !reduceMotion_) {
        const float phase = static_cast<float>((nowMs - countdownStart_) / 1000.0) * 2 * kPi;
        visual.led = 0.5f - 0.5f * std::cos(phase);
    }
    return visual;
}

float Animator::keyPress(const std::string& id, double nowMs) const {
    const auto it = keys_.find(id);
    return it == keys_.end() ? 0.0f : it->second.value(nowMs);
}

float Animator::backlight(double nowMs) const {
    if (countdownStart_ >= 0) {
        return std::clamp(1.0f - static_cast<float>((nowMs - countdownStart_) / config_.countdownMs),
                          0.0f, 1.0f);
    }
    return power_.value(nowMs);
}

float Animator::lcdOpacity(double nowMs) const { return lcdOpacity_.value(nowMs); }
float Animator::eqSweep(double nowMs) const { return eqSweep_.value(nowMs); }

float Animator::coverOpacity(double nowMs) const {
    const float visible = coverVisible_.value(nowMs);
    return coverTurning_ && coverFlip_ ? visible : visible * (hasCover_ ? cover_.value(nowMs) : 1.0f);
}

float Animator::coverAngle(double nowMs) const {
    if (!coverTurning_ || !coverFlip_ || !cover_.active(nowMs)) {
        return 0;
    }
    const float t = cover_.value(nowMs);
    return t < 0.5f ? t * kPi : (t - 1.0f) * kPi;
}

bool Animator::coverShowsNew(double nowMs) const {
    return !coverTurning_ || !coverFlip_ || cover_.value(nowMs) >= 0.5f;
}

float Animator::dim(double nowMs) const {
    return 0.5f * std::max({bt_.value(nowMs), pin_.value(nowMs), ir_.value(nowMs)});
}

bool Animator::active(double nowMs) const {
    for (const auto& item : buttons_) {
        const ButtonAnim& a = item.second;
        if (a.press.active(nowMs) || a.led.active(nowMs) || a.enabled.active(nowMs) || a.blinkWave ||
            (a.held && item.first == "bluetooth" && !reduceMotion_ &&
             nowMs - a.heldSince < config_.longPressMs + 50)) {
            return true;
        }
    }
    for (const auto& key : keys_) {
        if (key.second.active(nowMs)) {
            return true;
        }
    }
    for (const Tween* tween : {&power_, &eqSweep_, &lcdOpacity_, &bt_, &pin_, &ir_, &selection_,
                               &cover_, &coverVisible_}) {
        if (tween->active(nowMs)) {
            return true;
        }
    }
    if (sequence_.active()) {
        return true;
    }
    // Compte à rebours : atténuation et pulsation
    return countdownStart_ >= 0;
}

} // namespace cdp3d
