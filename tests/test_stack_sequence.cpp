// Mini-chaîne : durées, poses de départ et d'arrivée, cadrage des deux boîtiers,
// empilement sans jour, et identité avec la séquence à un seul boîtier
#include "test_check.h"
#include "gles_core/ui_settings.h"

#include "gles_core/stack.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>

using namespace cdp3d;

namespace {

bool same(const glm::mat4& a, const glm::mat4& b, float tolerance = 1e-2f) {
    for (int c = 0; c < 4; ++c) {
        for (int r = 0; r < 4; ++r) {
            if (std::abs(a[c][r] - b[c][r]) > tolerance) {
                return false;
            }
        }
    }
    return true;
}

Point onScreen(const Camera& camera, const glm::vec3& world) {
    const Point flat = camera.project({world.x, kSceneHeight - world.y}, world.z);
    return flat;
}

} // namespace

int main() {
    const SequenceConfig config = packSequence();
    StackSequence sequence;
    sequence.configure(config);
    CHECK(!sequence.running(0));
    sequence.start(1000);
    // 1 s de recul, 0,6 s de pause, 1 s de retour
    CHECK(sequence.durationMs() == 2600);
    CHECK(sequence.state(1000) == StackSequence::State::Recoil && sequence.recoil(1000) == 0);
    CHECK(std::abs(sequence.recoil(1500) - 0.5f) < 1e-3f);
    CHECK(sequence.state(2300) == StackSequence::State::Pause && sequence.recoil(2300) == 1);
    CHECK(sequence.state(2700) == StackSequence::State::Return);
    CHECK(std::abs(sequence.recoil(3100) - 0.5f) < 1e-3f);
    CHECK(sequence.state(3601) == StackSequence::State::Idle && sequence.recoil(3601) == 0);
    sequence.stop();
    CHECK(!sequence.running(1500));

    CHECK(stackTravel(false, 0.4f) == 0 && stackTravel(true, 1) == 0);
    CHECK(stackTravel(true, 0) == 1 && std::abs(stackTravel(true, 0.25f) - 0.75f) < 1e-6f);

    const Camera camera;
    const std::vector<glm::vec3> box = playerBoundingPoints(config, 14, {});
    std::vector<glm::vec3> stack = box;
    const std::vector<glm::vec3> upper = stackPoints(box, kStackStep);
    stack.insert(stack.end(), upper.begin(), upper.end());
    const ViewRect view;

    // Un seul boîtier : les transformations de la séquence d'origine
    const glm::vec3 framed = framedCenter(config, box, camera.eye(), view);
    for (const float recoil : {0.0f, 0.2f, 0.7f, 1.0f}) {
        CHECK(same(stackModel(config, recoil, 0, box, camera.eye(), view),
                   playerModel(config, recoil, framed)));
    }

    // Départ et arrivée : la façade du boîtier de repère occupe l'écran
    for (const float pivot : {0.0f, kStackStep}) {
        const glm::mat4 rest = stackModel(config, 0, pivot, stack, camera.eye(), view);
        const glm::vec4 corner = rest * glm::vec4(0, pivot, 0, 1);
        const glm::vec4 opposite = rest * glm::vec4(kSceneWidth, pivot + kSceneHeight, 0, 1);
        CHECK(std::abs(corner.x) < 1e-3f && std::abs(corner.y) < 1e-3f);
        CHECK(std::abs(opposite.x - kSceneWidth) < 1e-3f &&
              std::abs(opposite.y - kSceneHeight) < 1e-3f);
        // Continuité à la fin du retour
        CHECK(same(stackModel(config, 1e-6f, pivot, stack, camera.eye(), view), rest, 0.05f));
    }

    // Les deux boîtiers se touchent sans jour ni interpénétration
    CHECK(upper.size() == box.size());
    CHECK(std::abs(upper[0].y - box[0].y - kSceneHeight) < 1e-6f);

    // Cadrage : tout tient avec 10 % de marge, quel que soit le pivot
    for (const float pivot : {0.0f, 300.0f, kStackStep}) {
        const glm::mat4 model = stackModel(config, 1.0f, pivot, stack, camera.eye(), view);
        const Camera flat = camera.damped(0);
        float widest = 0;
        for (const glm::vec3& point : stack) {
            const glm::vec3 world(model * glm::vec4(point, 1.0f));
            const Point at = onScreen(flat, world);
            widest = std::fmax(widest, std::abs(at.x - kSceneWidth / 2) / (kSceneWidth / 2));
            widest = std::fmax(widest, std::abs(at.y - kSceneHeight / 2) / (kSceneHeight / 2));
        }
        std::printf("pivot %.0f : occupation %.3f\n", pivot, widest);
        CHECK(widest <= 0.90f + 0.012f);
        CHECK(widest >= 0.80f);
    }
    return TEST_RESULT();
}
