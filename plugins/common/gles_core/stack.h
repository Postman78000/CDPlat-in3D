#pragma once

// Mini-chaîne (§3.13) : plusieurs boîtiers de même taille empilés, qui reculent
// et tournent ensemble selon la séquence du lecteur de CD, puis reviennent face
// à l'utilisateur devant le boîtier d'arrivée. Avec un seul boîtier, les
// transformations sont celles de player_sequence

#include "camera.h"
#include "player_sequence.h"

#include <glm/glm.hpp>

#include <functional>
#include <vector>

namespace cdp3d {

// Hauteur d'un boîtier : le suivant est posé dessus
constexpr float kStackStep = kSceneHeight;

// Durée de la pause, pile vue de trois quarts, quand l'appareil d'arrivée n'a
// pas de séquence propre
constexpr float kStackPauseMs = 600.0f;

// Séquence d'une arrivée sans tiroir : recul, pause, retour
class StackSequence {
public:
    enum class State { Idle, Recoil, Pause, Return };

    void configure(const SequenceConfig& config) { config_ = config; }
    void start(double nowMs) {
        start_ = nowMs;
        running_ = true;
    }
    void stop() { running_ = false; }
    State state(double nowMs) const;
    bool running(double nowMs) const { return state(nowMs) != State::Idle; }
    float recoil(double nowMs) const;   // 0 : de face ; 1 : reculé et tourné
    double durationMs() const {
        return config_.recoilMs + kStackPauseMs + config_.returnMs;
    }

private:
    SequenceConfig config_;
    double start_{0};
    bool running_{false};
};

// Avancement du point de pivot entre le départ (0) et l'arrivée (1) : il ne se
// déplace que pendant le retour, au même rythme que lui
inline float stackTravel(bool returning, float recoil) { return returning ? 1.0f - recoil : 0.0f; }

// Points à garder à l'écran d'un boîtier placé à `offsetY` dans la pile
std::vector<glm::vec3> stackPoints(const std::vector<glm::vec3>& boxPoints, float offsetY);

// Pile -> monde. `pivotY` : hauteur dans la pile du boîtier qui tient lieu de
// repère ; au repos, sa façade occupe exactement l'écran
glm::mat4 stackModel(const SequenceConfig& config, float recoil, float pivotY,
                     const std::vector<glm::vec3>& points, const glm::vec3& eye,
                     const ViewRect& view);

// Repère de dessin d'un boîtier : tout y est exprimé dans ses coordonnées
struct StackFrame {
    glm::mat4 viewProjection{1};
    glm::vec3 eye{0};
    glm::mat4 rotation{1};
    float pixelScale{1};
};

struct StackBox {
    float offsetY{0};
    std::vector<glm::vec3> points;     // dans le repère du boîtier
    std::function<void(const StackFrame&)> draw;
    // false : le boîtier est dessiné mais ne compte pas dans le cadrage (insertion de la clé :
    // seul le lecteur affiché est cadré, la pile déborde)
    bool framed{true};
};

// Image complète de la pile : efface la fenêtre puis dessine chaque boîtier
// `frame` : dimensions de la scène cadrée au repos (standard, ou pile de 1920 x 1080)
void renderStack(const SequenceConfig& config, float recoil, float pivotY,
                 const std::vector<StackBox>& boxes, const Camera& camera,
                 const Viewport& viewport, SceneFormat frame = kStandardFormat);

} // namespace cdp3d
