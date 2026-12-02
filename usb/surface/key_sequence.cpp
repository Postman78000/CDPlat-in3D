#include "key_sequence.h"

#include <algorithm>
#include <cmath>

namespace usbsurf {

namespace {

constexpr float kPi = 3.14159265358979f;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

// Mêmes courbes que gles_core/anim.h, sans en dépendre
float easeOut(float t) {
    const float k = 1.0f - clamp01(t);
    return 1.0f - k * k * k;
}

float easeIn(float t) {
    const float k = clamp01(t);
    return k * k * k;
}

float easeInOut(float t) {
    const float k = clamp01(t);
    return k < 0.5f ? 4.0f * k * k * k : 1.0f - std::pow(-2.0f * k + 2.0f, 3.0f) / 2.0f;
}

float mix(float a, float b, float t) { return a + (b - a) * t; }

constexpr KeyPhase kInsertOrder[] = {KeyPhase::Recoil, KeyPhase::Appear, KeyPhase::Approach,
                                     KeyPhase::Insert, KeyPhase::Return};
constexpr KeyPhase kRemoveOrder[] = {KeyPhase::Recoil, KeyPhase::Extract, KeyPhase::Away,
                                     KeyPhase::Return};

} // namespace

double KeySequence::phaseLength(KeyPhase phase) const {
    switch (phase) {
        case KeyPhase::Recoil: return config_.recoilMs;
        case KeyPhase::Appear: return config_.appearMs;
        case KeyPhase::Approach: return config_.approachMs;
        case KeyPhase::Insert: return config_.insertMs;
        case KeyPhase::Extract: return config_.extractMs;
        case KeyPhase::Away: return config_.awayMs;
        case KeyPhase::Return: return config_.returnMs;
        case KeyPhase::Idle: break;
    }
    return 0;
}

double KeySequence::phaseStart(KeyPhase phase) const {
    double at = 0;
    const auto add = [&](const KeyPhase* order, size_t count) {
        for (size_t i = 0; i < count && order[i] != phase; ++i) {
            at += phaseLength(order[i]);
        }
    };
    if (motion_ == KeyMotion::Insert) {
        add(kInsertOrder, std::size(kInsertOrder));
    } else if (motion_ == KeyMotion::Remove) {
        add(kRemoveOrder, std::size(kRemoveOrder));
    }
    return at;
}

double KeySequence::durationMs(KeyMotion motion) const {
    double total = 0;
    if (motion == KeyMotion::Insert) {
        for (const KeyPhase phase : kInsertOrder) {
            total += phaseLength(phase);
        }
    } else if (motion == KeyMotion::Remove) {
        for (const KeyPhase phase : kRemoveOrder) {
            total += phaseLength(phase);
        }
    }
    return total;
}

void KeySequence::start(KeyMotion motion, double nowMs) {
    motion_ = motion;
    start_ = nowMs;
    done_ = motion == KeyMotion::None;
}

void KeySequence::finish() { done_ = true; }

bool KeySequence::running(double nowMs) const {
    return !done_ && motion_ != KeyMotion::None && nowMs - start_ < durationMs(motion_);
}

KeyPhase KeySequence::phase(double nowMs) const {
    if (!running(nowMs)) {
        return KeyPhase::Idle;
    }
    const double elapsed = std::max(0.0, nowMs - start_);
    double end = 0;
    const KeyPhase* first = motion_ == KeyMotion::Insert ? kInsertOrder : kRemoveOrder;
    const size_t count = motion_ == KeyMotion::Insert ? std::size(kInsertOrder) : std::size(kRemoveOrder);
    for (size_t i = 0; i < count; ++i) {
        end += phaseLength(first[i]);
        if (elapsed < end) {
            return first[i];
        }
    }
    return KeyPhase::Idle;
}

float KeySequence::recoil(double nowMs) const {
    const KeyPhase current = phase(nowMs);
    if (current == KeyPhase::Idle) {
        return 0.0f;
    }
    const double length = phaseLength(current);
    const float t = length > 0 ? static_cast<float>((nowMs - start_ - phaseStart(current)) / length) : 1.0f;
    if (current == KeyPhase::Recoil) {
        return easeInOut(t);
    }
    if (current == KeyPhase::Return) {
        return 1.0f - easeInOut(t);
    }
    return 1.0f;
}

KeyPose KeySequence::restPose(bool inserted) const {
    KeyPose pose;
    pose.visible = inserted;
    pose.distanceMm = -config_.insertDepthMm;
    pose.ledOn = inserted;
    return pose;
}

KeyPose KeySequence::pose(double nowMs) const {
    const KeyPhase current = phase(nowMs);
    if (current == KeyPhase::Idle) {
        return restPose(motion_ == KeyMotion::Insert);   // après un retrait : plus de clé
    }
    const double length = phaseLength(current);
    const float u = length > 0 ? clamp01(static_cast<float>((nowMs - start_ - phaseStart(current)) / length)) : 1.0f;
    const KeySequenceConfig& c = config_;
    KeyPose pose;
    if (motion_ == KeyMotion::Insert) {
        switch (current) {
            case KeyPhase::Appear:
                pose.visible = true;
                pose.alpha = u;
                pose.distanceMm = c.startDistanceMm;
                break;
            case KeyPhase::Approach:
                pose.visible = true;
                pose.distanceMm = mix(c.startDistanceMm, c.approachDistanceMm, easeOut(u));
                pose.arcMm = c.arcMm * std::sin(kPi * u) * (1.0f - u);
                break;
            case KeyPhase::Insert: {
                pose.visible = true;
                const float deepest = -(c.insertDepthMm + c.overshootMm);
                const float f = std::clamp(c.clickAt, 0.05f, 0.95f);
                if (u < f) {
                    pose.distanceMm = mix(c.approachDistanceMm, deepest, easeOut(u / f));
                } else {
                    pose.distanceMm = mix(deepest, -c.insertDepthMm, easeInOut((u - f) / (1.0f - f)));
                    pose.ledOn = true;
                }
                break;
            }
            case KeyPhase::Return:
                return restPose(true);
            default:
                break;   // Recoil : la clé n'est pas encore là
        }
        return pose;
    }
    // Retrait
    switch (current) {
        case KeyPhase::Recoil:
            return restPose(true);
        case KeyPhase::Extract:
            pose.visible = true;
            pose.distanceMm = mix(-c.insertDepthMm, 0.0f, easeInOut(u));
            pose.ledOn = pose.distanceMm < 0;
            break;
        case KeyPhase::Away:
            pose.visible = true;
            pose.alpha = 1.0f - easeInOut(u);
            pose.distanceMm = mix(0.0f, c.startDistanceMm, easeIn(u));
            break;
        default:
            break;   // Return : la clé a disparu
    }
    return pose;
}

double KeySequence::clickAtMs() const {
    if (motion_ != KeyMotion::Insert) {
        return -1;
    }
    const float f = std::clamp(config_.clickAt, 0.05f, 0.95f);
    return start_ + phaseStart(KeyPhase::Insert) + phaseLength(KeyPhase::Insert) * f;
}

bool KeyShow::update(double nowMs, bool hasKey, const std::string& id, const std::string& name,
                     bool animate) {
    bool click = false;
    if (clickPending_ && sequence_.clickAtMs() >= 0 && nowMs >= sequence_.clickAtMs()) {
        clickPending_ = false;
        click = true;
    }
    if (sequence_.running(nowMs)) {
        return click;              // les événements attendent la fin de la séquence
    }
    if (shown_ && hasKey && id == id_) {
        name_ = name;              // renommage : c'est la même clé
        return click;
    }
    if (!shown_ && !hasKey) {
        return click;
    }
    if (!animate) {
        shown_ = hasKey;
        id_ = hasKey ? id : std::string();
        name_ = hasKey ? name : std::string();
        return click;
    }
    if (shown_) {
        sequence_.start(KeyMotion::Remove, nowMs);   // retirée ou remplacée
        shown_ = false;
        id_.clear();
    } else {
        sequence_.start(KeyMotion::Insert, nowMs);
        clickPending_ = true;
        shown_ = true;
        id_ = id;
        name_ = name;
    }
    return click;
}

bool KeyShow::skip(double nowMs) {
    if (!sequence_.running(nowMs)) {
        return false;
    }
    sequence_.finish();
    clickPending_ = false;
    return true;
}

void KeyShow::settle() {
    sequence_.finish();
    clickPending_ = false;
}

KeyPose KeyShow::pose(double nowMs) const {
    return sequence_.running(nowMs) ? sequence_.pose(nowMs) : sequence_.restPose(shown_);
}

} // namespace usbsurf
