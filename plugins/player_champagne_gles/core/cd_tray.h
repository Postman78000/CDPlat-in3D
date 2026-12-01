#pragma once

// Tiroir CD : maillages générés par le code et nœuds animables.
// Aucune dépendance au GPU.
//
// Repère local du chariot (son nœud) : origine au centre de la face avant,
// dans le plan de la façade ; x à droite, y en haut, z vers l'utilisateur.
// Fermé, la face avant est en z = 0 et le plateau s'étend vers les z négatifs.

#include "cd_tray_config.h"
#include "geometry.h"
#include "sequence_config.h"

#include <glm/glm.hpp>

namespace cdp3d {

// Dimensions déduites des réglages et de l'ouverture
struct CdTrayDimensions {
    float plateWidth{0};
    float plateDepth{0};
    float unitsPerMm{0};
    float discRadius{0};       // logement de 120 mm, jeu compris
    float smallRadius{0};      // 0 : pas de logement de 80 mm
    float discCenterZ{0};      // repère local, négatif
    float travel{0};
};

struct CdTrayMeshes {
    MeshData face;             // face avant : matière de la façade
    MeshData faceEdge;         // biseau de la face avant (vide sans biseau)
    MeshData body;             // intérieur : plateau, parois, dos de la face
    MeshData recess;           // intérieur : logements du disque, un ton plus sombre
    // Rainure autour de la face : fond et parois de l'ouverture. Fixe, dans le
    // même repère que le chariot fermé ; vide sans jeu
    MeshData groove;
};

// Jeu réellement appliqué autour de la face avant
float cdTrayFaceGap(const CdTrayConfig& config, const Opening& opening);

CdTrayDimensions cdTrayDimensions(const CdTrayConfig& config, const Opening& opening);

// `cornerSegments` : le même que la façade, pour que les contours coïncident.
// uv de la face avant : ceux de la façade à la position fermée. uv des autres
// surfaces : 0..1 (plan du plateau, ou périmètre et hauteur pour les parois)
CdTrayMeshes buildCdTray(const CdTrayConfig& config, const Opening& opening, int cornerSegments);

// Disque audio percé. Origine au centre de sa face inférieure, y suivant son
// axe ; uv à plat, 0..1 sur le diamètre (le rayon se lit dans les uv)
MeshData buildCdDisc(const CdTrayConfig& config, const Opening& opening);

// Position du tiroir et du CD à un instant donné (voir player_sequence.h)
struct CdTrayPose {
    float slide{0};            // 0 : fermé ; 1 : sorti
    float discLanding{0};      // 0 : au départ, au-dessus ; 1 : posé
    bool discVisible{false};
    bool discPrinted{false};   // pochette prête au départ du disque
    bool closed() const { return slide <= 0; }
};

// Nœud du chariot : repère local -> monde
glm::mat4 cdTrayNode(const CdTrayConfig& config, const Opening& opening, const CdTrayPose& pose);

// Repère d'un disque posé dans le logement : origine au centre, au fond ; y est
// l'axe du disque. Un disque attaché au chariot se dessine avec
// cdTrayNode(...) * cdTrayDiscAnchor(...) * sa transformation propre
glm::mat4 cdTrayDiscAnchor(const CdTrayConfig& config, const Opening& opening);

// CD en cours de descente ou posé : repère du maillage -> lecteur. Il descend le
// long de l'axe Y ; posé (landing = 1), il vaut cdTrayNode(...) *
// cdTrayDiscAnchor(...) et suit donc le tiroir
glm::mat4 cdTrayDiscModel(const CdTrayConfig& config, const SequenceConfig& sequence,
                          const Opening& opening, const CdTrayPose& pose);
// Rotation restante du disque sur son axe, en radians
float cdTrayDiscSpin(const SequenceConfig& sequence, const CdTrayPose& pose);

} // namespace cdp3d
