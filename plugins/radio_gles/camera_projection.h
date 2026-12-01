#pragma once

// Contacts en 3D : le même rayon que le dessin, parallaxe compris

#include "radio/surface/radio_interaction.h"
#include "gles_core/camera.h"

namespace radio3d {

class CameraProjection : public SurfaceProjection {
public:
    explicit CameraProjection(const cdp3d::Camera& camera) : camera_(camera) {}
    Point toPlane(Point screen, float z) const override { return camera_.unproject(screen, z); }
    bool contains(const Rect& rect, float z, Point screen) const override {
        return cdp3d::quadContains(camera_.projectRect(rect, z), screen);
    }

private:
    const cdp3d::Camera& camera_;
};

} // namespace radio3d
