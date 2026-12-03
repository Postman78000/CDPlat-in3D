#pragma once

// Contacts et gestes d'une façade -> entrées de la logique d'écran (§4.3, §4.1).
// Sans GPU ni SDL. Les positions sont en coordonnées de scène (écran)

#include "radio_layout.h"
#include "radio/ui/radio_ui_controller.h"

#include <string>
#include <vector>

namespace radio3d {

using Inputs = std::vector<webradio::RadioInput>;

// Passage de l'écran au plan de la façade : par la caméra en 3D, direct en 2D
class SurfaceProjection {
public:
    virtual ~SurfaceProjection() = default;
    // Point du plan à la hauteur z vu à la position écran donnée
    virtual Point toPlane(Point screen, float z) const = 0;
    // Le rectangle de la façade placé à la hauteur z contient-il ce point ?
    virtual bool contains(const Rect& rect, float z, Point screen) const = 0;
};

class FlatProjection : public SurfaceProjection {
public:
    Point toPlane(Point screen, float) const override { return screen; }
    bool contains(const Rect& rect, float, Point screen) const override {
        return rect.contains(screen);
    }
};

class RadioInteraction {
public:
    static constexpr float kDeadZone = 0.25f;      // fraction du rayon
    static constexpr float kStartDeg = 4.0f;       // rotation avant effet
    static constexpr float kNotchDeg = 15.0f;      // un cran de STATION
    static constexpr float kVolumeSweepDeg = 270.0f;
    static constexpr float kDragStart = 8.0f;      // glisser de la liste

    explicit RadioInteraction(const FacadeLayout& layout) : layout_(layout) {}

    void pointerDown(Point screen, const webradio::RadioView& view, const SurfaceProjection& projection,
                     Inputs& out);
    void pointerMove(Point screen, const webradio::RadioView& view, const SurfaceProjection& projection,
                     Inputs& out);
    void pointerUp(Point screen, const webradio::RadioView& view, const SurfaceProjection& projection,
                   Inputs& out);
    void pointerCancel(Inputs& out);
    // direction > 0 : molette vers le bas
    void wheel(Point screen, int direction, const webradio::RadioView& view,
               const SurfaceProjection& projection, Inputs& out) const;

    // Commande visée (« next », « station »…), « ok », « pays:N » ; vide : rien
    std::string hitTest(Point screen, const webradio::RadioView& view,
                        const SurfaceProjection& projection) const;

    // Un contact est en cours : le parallaxe est alors gelé
    bool pointerActive() const { return active_; }
    // Bouton rotatif tenu (identifiant d'élément), et rotation en cours de son
    // capuchon pas encore reflétée par le modèle de vue (aimantation au cran)
    const std::string& heldKnob() const { return knob_; }
    // Curseur de volume tenu (identifiant d'élément), vide : aucun
    const std::string& heldSlider() const { return slider_; }
    float knobOffsetDeg() const { return offset_; }

    // Angle du doigt autour d'un bouton, mesuré dans le plan de son dessus :
    // 0 vers le haut, sens horaire, dans ]-180, 180]. false : zone morte
    bool fingerAngle(const Element& knob, Point screen, const SurfaceProjection& projection,
                     float& degrees) const;

private:
    const Element* element(const std::string& command) const;
    void turn(float degrees, Inputs& out);
    // Curseur de volume : le volume suit la hauteur du doigt sur la rainure
    void followSlider(Point screen, const SurfaceProjection& projection, Inputs& out);

    const FacadeLayout& layout_;
    bool active_{false};
    std::string pressed_;      // commande enfoncée
    std::string knob_;         // identifiant du bouton rotatif capturé
    std::string slider_;       // identifiant du curseur de volume capturé
    bool angleKnown_{false};
    float lastAngle_{0};
    bool turning_{false};
    float pending_{0};         // rotation avant le seuil de départ
    float offset_{0};          // reste du cran en cours (STATION)
    float volume_{0};          // volume continu pendant le geste
    int sentVolume_{0};
    // Liste des pays
    bool list_{false};
    bool dragged_{false};
    float dragY_{0};
    float dragRest_{0};
};

} // namespace radio3d
