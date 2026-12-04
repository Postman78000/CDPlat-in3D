#pragma once

// Caméra à axe décalé : le plan z = 0 coïncide toujours au pixel près avec la
// mise en page 2D, quel que soit le parallaxe ; seuls les reliefs se décalent.
// Les zones tactiles posées sur la façade ne bougent donc jamais (§3.3, §4.3).

#include "camera_config.h"
#include "types.h"

#include <glm/glm.hpp>

#include <array>

namespace cdp3d {

class Camera {
public:
    // Caméra des réglages communs du pack (commun/camera.json), scène standard
    Camera();
    explicit Camera(const CameraConfig& config, SceneFormat format = kStandardFormat);
    SceneFormat format() const { return format_; }

    // Même caméra, mais dont les points de la mise en page (project, unproject, projectRect) sont
    // ceux d'un appareil posé dans la scène : `originWorldY` est la hauteur monde de son bord
    // supérieur. Les positions à l'écran restent dans le repère de la scène entière (pile)
    Camera forFrame(float originWorldY) const {
        Camera other = *this;
        other.originY_ = originWorldY;
        return other;
    }

    // Décalage de parallaxe ajouté à l'inclinaison de base
    void setAngles(float yawDeg, float pitchDeg);

    // Position de l'œil, en coordonnées monde (y vers le haut)
    glm::vec3 eye() const { return eye_; }
    // Monde -> clip, pour toute la scène
    glm::mat4 viewProjection() const;
    // Même caméra, élargie à un rectangle du plan z = 0 (la fenêtre entière), et
    // voyant au moins jusqu'à la profondeur `deepest`
    glm::mat4 viewProjection(float left, float right, float bottom, float top,
                             float deepest) const;
    // Caméra dont le parallaxe est réduit : `keep` = 1 inchangé, 0 : au repos
    Camera damped(float keep) const;

    // Point de la mise en page à la hauteur z -> position apparente à l'écran,
    // exprimée dans le repère de la mise en page
    Point project(Point layout, float z) const;
    // Inverse : point du plan z vu à la position écran donnée
    Point unproject(Point screen, float z) const;
    // Les quatre coins projetés d'un rectangle placé à la hauteur z
    std::array<Point, 4> projectRect(const Rect& rect, float z) const;

private:
    SceneFormat format_;
    float originY_;   // hauteur monde du haut du repère de la mise en page
    float distance_;
    float basePitchDeg_;
    glm::vec3 eye_{};
    float yawDeg_{0};
    float pitchDeg_{0};
};

// Test point dans quadrilatère convexe
bool quadContains(const std::array<Point, 4>& quad, Point p);

// Scène (1024x600 par défaut) centrée et mise à l'échelle dans la fenêtre (en pixels)
struct Viewport {
    float scale{1};
    float offsetX{0};
    float offsetY{0};   // depuis le haut de la fenêtre
    int windowWidth{1024};
    int windowHeight{600};

    static Viewport fit(int windowWidth, int windowHeight, SceneFormat format = kStandardFormat);
    Point toScene(float windowX, float windowY) const {
        return {(windowX - offsetX) / scale, (windowY - offsetY) / scale};
    }
};

// Parallaxe : souris, dérive au repos sur écran tactile, gel pendant l'appui
class Parallax {
public:
    Parallax(const CameraConfig& config, bool enabled, bool idleDrift,
             SceneFormat format = kStandardFormat);

    void mouseMoved(Point scene);
    void touchUsed() { mouseSeen_ = false; }
    void setPressed(bool pressed) { pressed_ = pressed; }
    // Retourne true si les angles ont changé (une image est nécessaire)
    bool update(double nowMs);
    float yawDeg() const { return yaw_; }
    float pitchDeg() const { return pitch_; }

private:
    CameraConfig config_;
    bool enabled_;
    bool idleDrift_;
    SceneFormat format_;
    bool pressed_{false};
    bool mouseSeen_{false};
    Point mouse_;
    float yaw_{0};
    float pitch_{0};
    double lastMs_{-1};
};

} // namespace cdp3d
