#pragma once

// Réglages de la caméra et du parallaxe (section scene3d.camera)

namespace cdp3d {

struct CameraConfig {
    float fovDeg{20.0f};
    float pitchDeg{4.0f};
    bool parallax{true};
    float parallaxYawDeg{3.0f};
    float parallaxPitchDeg{2.0f};
    float idlePeriodS{20.0f};
    float idleAmplitudeDeg{1.5f};
};

} // namespace cdp3d
