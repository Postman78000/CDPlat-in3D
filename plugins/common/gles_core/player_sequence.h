#pragma once

// Séquence de mise sous tension : machine à états, transformation du lecteur et
// cadrage automatique. Aucune dépendance au GPU ni au système.
//
// Hiérarchie des transformations :
//   lecteur (playerModel)      façade, boutons, écrans, boîtier
//     └ tiroir (cdTrayNode)    translation le long de l'axe Z du lecteur
//         └ CD (cdTrayDiscModel)  descente le long de l'axe Y, puis immobile

#include "sequence_config.h"
#include "sequence_pose.h"

#include <glm/glm.hpp>

#include <vector>

namespace cdp3d {

enum class SequenceState {
    Idle,       // lecteur de face
    Recoil,     // recul et rotation
    Opening,    // le tiroir sort ; puis attend la pochette si nécessaire
    DiscDrop,   // le CD se pose
    Closing,    // le tiroir rentre avec le CD
    Return      // retour de face
};
const char* sequenceStateName(SequenceState state);

// Avancée dans le temps réel : indépendante de la cadence d'affichage. Un grand
// pas de temps traverse plusieurs états en respectant leurs échéances
class PlayerSequence {
public:
    void configure(const SequenceConfig& config, bool enabled) {
        config_ = config;
        enabled_ = enabled;
    }
    // La mise sous tension lance la séquence ; l'extinction l'interrompt, et le
    // lecteur revient de face depuis sa position. `animate` faux (mouvements
    // réduits) : aucune animation. `coverReady` : pochette disponible
    void update(bool power, bool animate, double nowMs, bool coverReady = true);

    // Valeurs à l'instant `nowMs`, entre deux appels à update
    SequenceState state() const { return state_; }
    float recoil(double nowMs) const;      // 0 : de face ; 1 : reculé et tourné (adouci)
    CdTrayPose tray(double nowMs) const;

    // Une image, ou une mise à jour, reste nécessaire
    bool active() const { return state_ != SequenceState::Idle; }
    // Séquence de démarrage en cours : ses résultats ne sont pas encore montrés
    bool holding() const { return power_ && state_ != SequenceState::Idle; }

private:
    void enter(SequenceState state, double atMs);
    double duration() const;
    float progress(double nowMs) const;    // 0..1 dans la phase en cours
    float value(SequenceState moving, float rest, float target, double nowMs) const;
    void freeze(double nowMs);

    SequenceConfig config_;
    bool enabled_{true};
    SequenceState state_{SequenceState::Idle};
    double since_{0};
    // Valeurs linéaires au début de la phase en cours
    float recoil_{0};
    float open_{0};
    float disc_{0};
    bool discPresent_{false};
    bool printed_{false};
    bool waiting_{false};      // Opening : tiroir sorti, pochette attendue
    double waitFrom_{0};
    double readyAt_{-1};
    bool power_{false};
    bool first_{true};
};

// --------------------------------------------------------------- transformations
// Profondeur du boîtier, façade comprise
float playerDepth(const SequenceConfig& config);
// Boîtier de la façade `config.format` à l'épaisseur d'un smartphone (Android)
SequenceConfig phoneBody(SequenceConfig config);
// Centre du boîtier, au repos
glm::vec3 playerCenter(const SequenceConfig& config);
// Partie rotative de playerModel : Rx * Ry, à l'avancement `recoil`
glm::mat4 playerRotation(const SequenceConfig& config, float recoil);
// Lecteur -> monde. `framed` : position du centre en fin de recul. À recoil = 0,
// c'est exactement l'identité
glm::mat4 playerModel(const SequenceConfig& config, float recoil, const glm::vec3& framed);

// --------------------------------------------------------------- cadrage
// Partie visible du plan de la façade au repos (z = 0), en coordonnées monde
struct ViewRect {
    float left{0}, right{kSceneWidth}, bottom{0}, top{kSceneHeight};
};
// Fenêtre entière, bandes latérales comprises, pour un affichage centré à
// l'échelle `scale` avec les décalages donnés (en pixels)
ViewRect visibleRect(float scale, float offsetX, float offsetY, int windowWidth,
                     int windowHeight, SceneFormat format = kStandardFormat);

// Sommets à garder à l'écran : boîtier (boutons compris) et tiroir entièrement
// sorti, en coordonnées du lecteur au repos
std::vector<glm::vec3> playerBoundingPoints(const SequenceConfig& config, float frontHeight,
                                            const std::vector<glm::vec3>& trayOpen);

// Position du centre du lecteur après le recul : sur le rayon allant de l'oeil
// au centre de la fenêtre, au plus près tel que tous les points tournés tiennent
// dans la fenêtre réduite de la marge. Ne rapproche jamais le lecteur
glm::vec3 framedCenter(const SequenceConfig& config, const std::vector<glm::vec3>& points,
                       const glm::vec3& eye, const ViewRect& view);

} // namespace cdp3d
