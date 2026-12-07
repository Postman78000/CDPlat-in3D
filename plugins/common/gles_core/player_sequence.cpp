#include "player_sequence.h"

#include "anim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cdp3d {

const char* sequenceStateName(SequenceState state) {
    switch (state) {
        case SequenceState::Idle: return "Idle";
        case SequenceState::Recoil: return "Recul";
        case SequenceState::Opening: return "Ouverture";
        case SequenceState::DiscDrop: return "DeposeCD";
        case SequenceState::Closing: return "Fermeture";
        case SequenceState::Return: return "Retour";
    }
    return "?";
}

// Durée de la phase en cours : réduite au chemin restant après une interruption
double PlayerSequence::duration() const {
    switch (state_) {
        case SequenceState::Recoil: return config_.recoilMs * (1.0f - recoil_);
        case SequenceState::Opening: return config_.openMs * (1.0f - open_);
        case SequenceState::DiscDrop: return config_.discMs * (1.0f - disc_);
        case SequenceState::Closing: return config_.closeMs * open_;
        case SequenceState::Return: return config_.returnMs * recoil_;
        case SequenceState::Idle: break;
    }
    return 0;
}

float PlayerSequence::progress(double nowMs) const {
    const double length = duration();
    if (length <= 0) {
        return 1.0f;
    }
    return static_cast<float>(std::clamp((nowMs - since_) / length, 0.0, 1.0));
}

// Valeur linéaire : en mouvement dans la phase `moving`, de `rest` vers `target`
float PlayerSequence::value(SequenceState moving, float rest, float target,
                            double nowMs) const {
    return state_ == moving ? rest + (target - rest) * progress(nowMs) : rest;
}

// Fige les valeurs atteintes, avant de changer de phase en cours de route
void PlayerSequence::freeze(double nowMs) {
    const float recoil = state_ == SequenceState::Return
                             ? value(SequenceState::Return, recoil_, 0.0f, nowMs)
                             : value(SequenceState::Recoil, recoil_, 1.0f, nowMs);
    const float open = state_ == SequenceState::Closing
                           ? value(SequenceState::Closing, open_, 0.0f, nowMs)
                           : value(SequenceState::Opening, open_, 1.0f, nowMs);
    const float disc = value(SequenceState::DiscDrop, disc_, 1.0f, nowMs);
    recoil_ = recoil;
    open_ = open;
    disc_ = disc;
}

void PlayerSequence::enter(SequenceState state, double atMs) {
    state_ = state;
    since_ = atMs;
    waiting_ = false;
}

void PlayerSequence::update(bool power, bool animate, double nowMs, bool coverReady) {
    if (!enabled_ || !animate) {
        enter(SequenceState::Idle, nowMs);
        recoil_ = open_ = disc_ = 0;
        discPresent_ = false;
        power_ = power;
        first_ = false;
        return;
    }
    if (!first_ && power != power_) {
        // Les échéances passées d'abord : l'interruption part de l'état réel
        update(power_, animate, nowMs, coverReady);
        freeze(nowMs);
        const bool landed = discPresent_ && disc_ >= 1.0f;
        if (power) {
            readyAt_ = -1;
            // Un disque déjà posé sur un tiroir sorti reste en place
            if (!landed || open_ <= 0) {
                discPresent_ = false;
                disc_ = 0;
            }
            enter(SequenceState::Recoil, nowMs);
        } else if (state_ != SequenceState::Idle) {
            if (!landed) {
                discPresent_ = false;     // un disque en l'air disparaît
                disc_ = 0;
            }
            enter(open_ > 0 ? SequenceState::Closing : SequenceState::Return, nowMs);
        }
    }
    power_ = power;
    first_ = false;

    // La pochette doit rester disponible : un changement de disque la retire
    if (!coverReady) {
        readyAt_ = -1;
    } else if (readyAt_ < 0) {
        readyAt_ = nowMs;
    }

    // Passe toutes les échéances dépassées
    while (state_ != SequenceState::Idle) {
        if (waiting_) {
            const double deadline = waitFrom_ + config_.coverWaitMs;
            const double ready = std::max(waitFrom_, readyAt_);
            const bool printed = readyAt_ >= 0 && ready <= deadline && nowMs >= ready;
            if (!printed && nowMs < deadline) {
                break;
            }
            printed_ = printed;
            discPresent_ = true;
            enter(SequenceState::DiscDrop, printed ? ready : deadline);
            continue;
        }
        const double end = since_ + duration();
        if (nowMs < end) {
            break;
        }
        switch (state_) {
            case SequenceState::Recoil:
                recoil_ = 1;
                enter(SequenceState::Opening, end);
                break;
            case SequenceState::Opening:
                open_ = 1;
                if (discPresent_) {
                    enter(SequenceState::DiscDrop, end);
                } else {
                    since_ = end;
                    waiting_ = true;
                    waitFrom_ = end;
                }
                break;
            case SequenceState::DiscDrop:
                disc_ = 1;
                enter(SequenceState::Closing, end);
                break;
            case SequenceState::Closing:
                open_ = 0;
                enter(SequenceState::Return, end);
                break;
            case SequenceState::Return:
                recoil_ = 0;
                disc_ = 0;
                discPresent_ = false;     // le CD est dans le lecteur
                enter(SequenceState::Idle, end);
                break;
            case SequenceState::Idle:
                break;
        }
    }
}

float PlayerSequence::recoil(double nowMs) const {
    const float linear = state_ == SequenceState::Return
                             ? value(SequenceState::Return, recoil_, 0.0f, nowMs)
                             : value(SequenceState::Recoil, recoil_, 1.0f, nowMs);
    return easeCubicInOut(linear);
}

CdTrayPose PlayerSequence::tray(double nowMs) const {
    CdTrayPose pose;
    float open = open_;
    if (!waiting_) {
        open = state_ == SequenceState::Closing
                   ? value(SequenceState::Closing, open_, 0.0f, nowMs)
                   : value(SequenceState::Opening, open_, 1.0f, nowMs);
    }
    pose.slide = easeCubicInOut(open);
    pose.discVisible = discPresent_;
    pose.discPrinted = discPresent_ && printed_;
    pose.discLanding = value(SequenceState::DiscDrop, disc_, 1.0f, nowMs);
    return pose;
}

float playerDepth(const SequenceConfig& config) { return config.depthRatio * kSceneWidth; }

SequenceConfig phoneBody(SequenceConfig config) {
    const float side = std::max(config.format.width, config.format.height);
    config.depthRatio = config.phoneDepthRatio * side / kSceneWidth;
    return config;
}

glm::vec3 playerCenter(const SequenceConfig& config) {
    return {config.format.width / 2, config.format.height / 2, -playerDepth(config) / 2};
}

glm::mat4 playerRotation(const SequenceConfig& config, float recoil) {
    // Rx * Ry : la rotation Y s'applique la première au point
    const glm::mat4 aroundX = glm::rotate(glm::mat4(1), glm::radians(config.pitchDeg * recoil),
                                          {1.0f, 0.0f, 0.0f});
    return glm::rotate(aroundX, glm::radians(config.yawDeg * recoil), {0.0f, 1.0f, 0.0f});
}

glm::mat4 playerModel(const SequenceConfig& config, float recoil, const glm::vec3& framed) {
    if (recoil <= 0) {
        return glm::mat4(1);    // au repos : aucun arrondi de calcul
    }
    const glm::vec3 rest = playerCenter(config);
    const glm::vec3 center = glm::mix(rest, framed, recoil);
    return glm::translate(glm::mat4(1), center) * playerRotation(config, recoil) *
           glm::translate(glm::mat4(1), -rest);
}

ViewRect visibleRect(float scale, float offsetX, float offsetY, int windowWidth,
                     int windowHeight, SceneFormat format) {
    const float inverse = 1.0f / std::max(scale, 1e-6f);
    ViewRect view;
    view.left = -offsetX * inverse;
    view.right = (static_cast<float>(windowWidth) - offsetX) * inverse;
    // offsetY se compte depuis le haut de la fenêtre ; le monde, vers le haut
    view.top = format.height + offsetY * inverse;
    view.bottom = view.top - static_cast<float>(windowHeight) * inverse;
    return view;
}

std::vector<glm::vec3> playerBoundingPoints(const SequenceConfig& config, float frontHeight,
                                            const std::vector<glm::vec3>& trayOpen) {
    std::vector<glm::vec3> points;
    for (const float x : {0.0f, config.format.width}) {
        for (const float y : {0.0f, config.format.height}) {
            for (const float z : {-playerDepth(config), frontHeight}) {
                points.push_back({x, y, z});
            }
        }
    }
    points.insert(points.end(), trayOpen.begin(), trayOpen.end());
    return points;
}

glm::vec3 framedCenter(const SequenceConfig& config, const std::vector<glm::vec3>& points,
                       const glm::vec3& eye, const ViewRect& view) {
    // Le centre se place en C(s) = eye + s * (W - eye), W étant le centre de la
    // fenêtre sur le plan z = 0 : il reste ainsi au milieu de l'image. Avec
    // D = eye.z et r le point tourné relatif au centre, sa projection s'écarte
    // du milieu de (r.x*D + (W.x - eye.x)*r.z) / (s*D - r.z), de même en y.
    // Il suffit de résoudre chaque inégalité en s et de garder la plus forte
    const float distance = eye.z;
    const glm::vec3 window((view.left + view.right) / 2, (view.bottom + view.top) / 2, 0.0f);
    const float keep = 1.0f - std::clamp(config.fitMargin, 0.0f, 0.8f);
    const float halfWidth = std::max(1.0f, (view.right - view.left) / 2 * keep);
    const float halfHeight = std::max(1.0f, (view.top - view.bottom) / 2 * keep);

    const glm::vec3 rest = playerCenter(config);
    float s = (distance - rest.z) / distance;       // ne rapproche jamais
    const glm::mat4 rotation = playerRotation(config, 1.0f);
    for (const glm::vec3& point : points) {
        const glm::vec3 r(rotation * glm::vec4(point - rest, 0.0f));
        const float acrossX = std::abs(r.x * distance + (window.x - eye.x) * r.z);
        const float acrossY = std::abs(r.y * distance + (window.y - eye.y) * r.z);
        s = std::max(s, (acrossX / halfWidth + r.z) / distance);
        s = std::max(s, (acrossY / halfHeight + r.z) / distance);
    }
    return eye + s * (window - eye);
}

} // namespace cdp3d
