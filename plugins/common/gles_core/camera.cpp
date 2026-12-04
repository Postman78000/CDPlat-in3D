#include "camera.h"
#include "ui_settings.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cdp3d {

namespace {
constexpr float kPi = 3.14159265358979f;
float radians(float degrees) { return degrees * kPi / 180.0f; }
}

Camera::Camera() : Camera(packCamera(), kStandardFormat) {}

Camera::Camera(const CameraConfig& config, SceneFormat format)
    : format_(format),
      originY_(format.height),
      distance_((format.height / 2) / std::tan(radians(config.fovDeg) / 2)),
      basePitchDeg_(config.pitchDeg) {
    setAngles(0, 0);
}

void Camera::setAngles(float yawDeg, float pitchDeg) {
    yawDeg_ = yawDeg;
    pitchDeg_ = pitchDeg;
    eye_ = {format_.width / 2 + distance_ * std::tan(radians(yawDeg)),
            format_.height / 2 + distance_ * std::tan(radians(basePitchDeg_ + pitchDeg)),
            distance_};
}

glm::mat4 Camera::viewProjection() const {
    const float nearPlane = distance_ * 0.5f;
    const float farPlane = distance_ * 1.5f;
    const float k = nearPlane / distance_;
    const glm::mat4 projection = glm::frustum(
        (0.0f - eye_.x) * k, (format_.width - eye_.x) * k,
        (0.0f - eye_.y) * k, (format_.height - eye_.y) * k, nearPlane, farPlane);
    return projection * glm::translate(glm::mat4(1.0f), -eye_);
}

glm::mat4 Camera::viewProjection(float left, float right, float bottom, float top,
                                 float deepest) const {
    const float nearPlane = distance_ * 0.5f;
    const float farPlane = std::max(distance_ * 1.5f, distance_ - deepest);
    const float k = nearPlane / distance_;
    const glm::mat4 projection =
        glm::frustum((left - eye_.x) * k, (right - eye_.x) * k, (bottom - eye_.y) * k,
                     (top - eye_.y) * k, nearPlane, farPlane);
    return projection * glm::translate(glm::mat4(1.0f), -eye_);
}

Camera Camera::damped(float keep) const {
    Camera other = *this;
    other.setAngles(yawDeg_ * keep, pitchDeg_ * keep);
    return other;
}

Point Camera::project(Point layout, float z) const {
    const float worldY = originY_ - layout.y;
    const float k = distance_ / (distance_ - z);
    const float x = eye_.x + (layout.x - eye_.x) * k;
    const float y = eye_.y + (worldY - eye_.y) * k;
    return {x, format_.height - y};
}

Point Camera::unproject(Point screen, float z) const {
    const float worldY = format_.height - screen.y;
    const float k = (distance_ - z) / distance_;
    const float x = eye_.x + (screen.x - eye_.x) * k;
    const float y = eye_.y + (worldY - eye_.y) * k;
    return {x, originY_ - y};
}

std::array<Point, 4> Camera::projectRect(const Rect& r, float z) const {
    return {project({r.x, r.y}, z), project({r.x + r.w, r.y}, z),
            project({r.x + r.w, r.y + r.h}, z), project({r.x, r.y + r.h}, z)};
}

bool quadContains(const std::array<Point, 4>& quad, Point p) {
    bool positive = false;
    bool negative = false;
    for (size_t i = 0; i < quad.size(); ++i) {
        const Point a = quad[i];
        const Point b = quad[(i + 1) % quad.size()];
        const float cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        positive = positive || cross > 0;
        negative = negative || cross < 0;
    }
    return !(positive && negative);
}

Viewport Viewport::fit(int windowWidth, int windowHeight, SceneFormat format) {
    Viewport v;
    v.windowWidth = std::max(1, windowWidth);
    v.windowHeight = std::max(1, windowHeight);
    v.scale = std::min(v.windowWidth / format.width, v.windowHeight / format.height);
    v.offsetX = (v.windowWidth - format.width * v.scale) / 2;
    v.offsetY = (v.windowHeight - format.height * v.scale) / 2;
    return v;
}

Parallax::Parallax(const CameraConfig& config, bool enabled, bool idleDrift, SceneFormat format)
    : config_(config), enabled_(enabled && config.parallax), idleDrift_(idleDrift),
      format_(format), mouse_{format.width / 2, format.height / 2} {}

void Parallax::mouseMoved(Point scene) {
    mouse_ = scene;
    mouseSeen_ = true;
}

bool Parallax::update(double nowMs) {
    const float elapsed =
        lastMs_ < 0 ? 0.0f : static_cast<float>(std::clamp(nowMs - lastMs_, 0.0, 100.0));
    lastMs_ = nowMs;
    if (!enabled_) {
        return false;
    }
    float targetYaw = 0;
    float targetPitch = 0;
    float timeConstant = 250.0f;
    if (pressed_) {
        // La cible ne doit pas bouger sous le doigt : retour au repos en 300 ms
        timeConstant = 75.0f;
    } else if (mouseSeen_) {
        const float nx = std::clamp(mouse_.x / format_.width * 2 - 1, -1.0f, 1.0f);
        const float ny = std::clamp(mouse_.y / format_.height * 2 - 1, -1.0f, 1.0f);
        targetYaw = nx * config_.parallaxYawDeg;
        targetPitch = -ny * config_.parallaxPitchDeg;
    } else if (idleDrift_) {
        const float phase =
            static_cast<float>(std::fmod(nowMs / (config_.idlePeriodS * 1000.0), 1.0)) * 2 * kPi;
        targetYaw = std::sin(phase) * std::min(config_.idleAmplitudeDeg, config_.parallaxYawDeg);
        targetPitch =
            std::sin(2 * phase) * std::min(config_.idleAmplitudeDeg, config_.parallaxPitchDeg) * 0.5f;
    }
    const float blend = 1.0f - std::exp(-elapsed / timeConstant);
    float yaw = yaw_ + (targetYaw - yaw_) * blend;
    float pitch = pitch_ + (targetPitch - pitch_) * blend;
    // Fin de course : le rendu à la demande doit pouvoir s'arrêter
    if (std::abs(targetYaw - yaw) < 0.01f && std::abs(targetPitch - pitch) < 0.01f &&
        (pressed_ || mouseSeen_ || !idleDrift_)) {
        yaw = targetYaw;
        pitch = targetPitch;
    }
    const bool changed = yaw != yaw_ || pitch != pitch_;
    yaw_ = yaw;
    pitch_ = pitch;
    return changed;
}

} // namespace cdp3d
