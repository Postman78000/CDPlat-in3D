#pragma once

// Réglages de la caméra et du parallaxe (section scene3d.camera)

namespace cdp3d {

struct CameraConfig {
    float fovDeg{};
    float pitchDeg{};
    bool parallax{};
    float parallaxYawDeg{};
    float parallaxPitchDeg{};
    float idlePeriodS{};
    float idleAmplitudeDeg{};
};

} // namespace cdp3d
