#pragma once

// État visuel animé (§5), déduit du modèle de vue et de l'appui local.
// Purement visuel : ne retarde et ne produit aucune commande.

#include "gles_core/anim.h"
#include "gles_core/player_sequence.h"
#include "scene_config.h"
#include "view_state.h"

#include <map>
#include <string>

namespace cdp3d {

struct ButtonVisual {
    float press{0};      // 0 : au repos ; 1 : enfoncé à fond (peut devenir négatif au retour)
    float led{0};        // 0 : couleur éteinte ; 1 : couleur allumée
    float travel{1};     // course réduite de moitié si désactivé
    float ring{0};       // progression de l'appui long, 0 : pas d'anneau
    float enabled{1};
};

class Animator {
public:
    Animator(const Scene3dConfig& config, bool reduceMotion, bool coverFlip);

    void setCoverFlip(bool flip) { coverFlip_ = flip; }
    // `pressed` : bouton ou touche de popup enfoncé localement
    void update(const ViewState& view, const std::string& pressed, double nowMs);
    // Une nouvelle image de pochette est disponible (ou plus aucune)
    void coverChanged(bool hasCover, double nowMs);

    ButtonVisual button(const std::string& name, double nowMs) const;
    float keyPress(const std::string& id, double nowMs) const;

    float backlight(double nowMs) const;     // rétroéclairage des LCD, 0..1
    float lcdOpacity(double nowMs) const;    // contenu des LCD (masqué sous une popup)
    float eqSweep(double nowMs) const;       // balayage à la mise sous tension, 0..1
    // Séquence de mise sous tension : état, recul du lecteur (0..1), tiroir et CD
    SequenceState sequenceState() const { return sequence_.state(); }
    float recoil(double nowMs) const { return override_ ? overrideRecoil_ : sequence_.recoil(nowMs); }
    CdTrayPose tray(double nowMs) const { return override_ ? overrideTray_ : sequence_.tray(nowMs); }
    // Impose le recul et le tiroir, sans séquence (outil d'export des images 2D : tiroir ouvert, de
    // face). N'agit pas sur l'état de la séquence ni sur le reste de l'animation.
    void forceSequencePose(float recoil, const CdTrayPose& tray) {
        override_ = true;
        overrideRecoil_ = recoil;
        overrideTray_ = tray;
    }
    bool sequenceRunning() const { return sequence_.active(); }
    // Démarrage en cours : écran et pochette gardent leur attente
    bool holdingResults() const { return sequence_.holding(); }
    float coverOpacity(double nowMs) const;
    float coverAngle(double nowMs) const;    // radians ; l'image change à mi-course
    bool coverShowsNew(double nowMs) const;

    float btOpen(double nowMs) const { return bt_.value(nowMs); }
    float pinOpen(double nowMs) const { return pin_.value(nowMs); }
    float irOpen(double nowMs) const { return ir_.value(nowMs); }
    float dim(double nowMs) const;           // assombrissement de la façade, 0..0.5
    // Position (en éléments) du surlignage de la liste Bluetooth
    float selection(double nowMs) const { return selection_.value(nowMs); }

    // Une image doit encore être dessinée
    bool active(double nowMs) const;

private:
    struct ButtonAnim {
        Tween press;
        Tween led;
        Tween enabled{1};
        bool held{false};
        bool blinkWave{false};   // Lecture/Pause en pause : clignote à 1 Hz, 50 % (core/transport_leds.h)
        bool initialised{false};
        double heldSince{0};
        float travel{1};
    };

    float duration(float ms) const { return reduceMotion_ ? 0 : ms; }
    void updatePress(Tween& tween, bool held, double nowMs) const;

    bool override_{false};
    float overrideRecoil_{0};
    CdTrayPose overrideTray_;
    AnimationConfig config_;
    bool reduceMotion_;
    bool coverFlip_;
    bool first_{true};

    std::map<std::string, ButtonAnim> buttons_;
    std::map<std::string, Tween> keys_;
    Tween power_;
    PlayerSequence sequence_;
    Tween eqSweep_{1};
    Tween lcdOpacity_{1};
    Tween bt_, pin_, ir_;
    Tween selection_;
    Tween cover_{1};
    Tween coverVisible_;
    bool power_on_{false};
    bool hasCover_{false};
    bool coverTurning_{false};
    double countdownStart_{-1};
    double nowCountdown_{0};
};

} // namespace cdp3d
