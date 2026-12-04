#include "stack.h"

#include "anim.h"
#include "gl.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cdp3d {

StackSequence::State StackSequence::state(double nowMs) const {
    if (!running_) {
        return State::Idle;
    }
    const double elapsed = nowMs - start_;
    if (elapsed < config_.recoilMs) {
        return State::Recoil;
    }
    if (elapsed < config_.recoilMs + pileSettings().pauseMs) {
        return State::Pause;
    }
    return elapsed < durationMs() ? State::Return : State::Idle;
}

float StackSequence::recoil(double nowMs) const {
    const double elapsed = nowMs - start_;
    switch (state(nowMs)) {
        case State::Recoil:
            return easeCubicInOut(
                static_cast<float>(std::max(0.0, elapsed) / config_.recoilMs));
        case State::Pause:
            return 1.0f;
        case State::Return:
            return 1.0f - easeCubicInOut(static_cast<float>(
                              (elapsed - config_.recoilMs - pileSettings().pauseMs) / config_.returnMs));
        case State::Idle:
            break;
    }
    return 0.0f;
}

std::vector<glm::vec3> stackPoints(const std::vector<glm::vec3>& boxPoints, float offsetY) {
    std::vector<glm::vec3> out = boxPoints;
    for (glm::vec3& point : out) {
        point.y += offsetY;
    }
    return out;
}

glm::mat4 stackModel(const SequenceConfig& config, float recoil, float pivotY,
                     const std::vector<glm::vec3>& points, const glm::vec3& eye,
                     const ViewRect& view) {
    const glm::mat4 lowered = glm::translate(glm::mat4(1), {0.0f, -pivotY, 0.0f});
    if (recoil <= 0) {
        return lowered;
    }
    // Le pivot est ramené à la place du lecteur seul : le cadrage et la rotation
    // sont alors ceux de la séquence d'origine
    const glm::vec3 framed = framedCenter(config, stackPoints(points, -pivotY), eye, view);
    return playerModel(config, recoil, framed) * lowered;
}

void renderStack(const SequenceConfig& config, float recoil, float pivotY,
                 const std::vector<StackBox>& boxes, const Camera& camera,
                 const Viewport& viewport, SceneFormat frame) {
    gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    std::vector<glm::vec3> points;
    for (const StackBox& box : boxes) {
        if (!box.framed) {
            continue;
        }
        const std::vector<glm::vec3> placed = stackPoints(box.points, box.offsetY);
        points.insert(points.end(), placed.begin(), placed.end());
    }
    const Camera seen = camera.damped(1.0f - recoil);
    // Recalculé à chaque image : un redimensionnement est pris en compte aussitôt
    const ViewRect window = visibleRect(viewport.scale, viewport.offsetX, viewport.offsetY,
                                        viewport.windowWidth, viewport.windowHeight, frame);
    const Camera rest = camera.damped(0.0f);
    const glm::mat4 model =
        stackModel(config, recoil, pivotY, points, rest.eye(), window);

    glm::mat4 projection;
    if (recoil > 0) {
        // Toute la fenêtre sert au cadrage ; le fond des boîtiers doit rester
        // devant le plan lointain
        const std::vector<glm::vec3> shifted = stackPoints(points, -pivotY);
        const glm::vec3 framed = framedCenter(config, shifted, rest.eye(), window);
        const float deepest =
            framed.z - 2 * frame.width - playerDepth(config);
        projection = seen.viewProjection(window.left, window.right, window.bottom, window.top,
                                         deepest);
    } else {
        // Au repos : exactement la vue de face, dans le cadre de la scène
        const int width = static_cast<int>(std::lround(frame.width * viewport.scale));
        const int height = static_cast<int>(std::lround(frame.height * viewport.scale));
        gl.Viewport(static_cast<int>(std::lround(viewport.offsetX)),
                    static_cast<int>(std::lround(viewport.windowHeight - viewport.offsetY)) -
                        height,
                    width, height);
        projection = camera.viewProjection();
    }
    for (const StackBox& box : boxes) {
        const glm::mat4 local =
            model * glm::translate(glm::mat4(1), {0.0f, box.offsetY, 0.0f});
        StackFrame boxFrame;
        boxFrame.viewProjection = projection * local;
        boxFrame.eye = glm::vec3(glm::inverse(local) * glm::vec4(seen.eye(), 1.0f));
        boxFrame.rotation = recoil > 0 ? playerRotation(config, recoil) : glm::mat4(1);
        boxFrame.pixelScale = std::clamp(viewport.scale, 1.0f, 2.0f);
        box.draw(boxFrame);
    }
}

} // namespace cdp3d
