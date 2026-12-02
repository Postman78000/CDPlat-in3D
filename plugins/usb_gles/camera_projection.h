#pragma once

// Contacts en 3D : le même rayon que le dessin, parallaxe compris

#include "gles_core/camera.h"
#include "usb/surface/usb_interaction.h"

namespace usb3d {

class CameraProjection : public usbsurf::SurfaceProjection {
public:
    explicit CameraProjection(const cdp3d::Camera& camera) : camera_(camera) {}
    usbsurf::Point toPlane(usbsurf::Point screen, float z) const override {
        return camera_.unproject(screen, z);
    }
    bool contains(const usbsurf::Rect& rect, float z, usbsurf::Point screen) const override {
        return cdp3d::quadContains(camera_.projectRect(rect, z), screen);
    }

private:
    const cdp3d::Camera& camera_;
};

} // namespace usb3d
