#pragma once

// Contacts et gestes de la façade USB -> entrées de la logique d'écran (§9.7,
// EF-VOL-02 à 04). Sans GPU ni SDL. Les positions sont en coordonnées de scène

#include "usb/ui/usb_input.h"
#include "usb/ui/usb_view.h"
#include "usb_carousel.h"
#include "usb_layout.h"

#include "usb_style.h"

#include <functional>
#include <string>
#include <vector>

namespace usbsurf {

using Inputs = std::vector<cdpusb::UsbInput>;

// Hauteurs au-dessus de la façade des pièces touchables : les contacts sont testés
// à la hauteur de leur dessus (parallaxe). Mêmes champs que le dessin (appareils/usb/scene.json)
namespace height {
inline float key() { return usbStyle().keyHeight; }
inline float modeKey() { return usbStyle().modeHeight; }
inline float slider() { return usbStyle().sliderHeight; }
inline float mute() { return usbStyle().muteHeight; }
} // namespace height

// Passage de l'écran au plan de la façade : par la caméra en 3D, direct en 2D
class SurfaceProjection {
public:
    virtual ~SurfaceProjection() = default;
    virtual Point toPlane(Point screen, float z) const = 0;
    virtual bool contains(const Rect& rect, float z, Point screen) const = 0;
};

class FlatProjection : public SurfaceProjection {
public:
    Point toPlane(Point screen, float) const override { return screen; }
    bool contains(const Rect& rect, float, Point screen) const override {
        return rect.contains(screen);
    }
};

class UsbInteraction {
public:
    static constexpr int kGrooveStep = 10;     // appui sur la rainure : 10 au plus (P20)
    static constexpr int kWheelStep = 2;       // molette et flèches : pas de 2

    explicit UsbInteraction(const FacadeLayout& layout);

    // Horloge en millisecondes (lancer du carrousel) ; horloge monotone par défaut, remplacée par
    // les tests
    void setClock(std::function<double()> clock) { clock_ = std::move(clock); }

    void pointerDown(Point screen, const cdpusb::UsbView& view, const SurfaceProjection& projection,
                     Inputs& out);
    void pointerMove(Point screen, const cdpusb::UsbView& view, const SurfaceProjection& projection,
                     Inputs& out);
    void pointerUp(Point screen, const cdpusb::UsbView& view, const SurfaceProjection& projection,
                   Inputs& out);
    void pointerCancel(Inputs& out);
    // direction > 0 : molette vers le bas
    void wheel(Point screen, int direction, const cdpusb::UsbView& view,
               const SurfaceProjection& projection, Inputs& out) const;

    // Zone visible de la fenêtre, en coordonnées de scène : le carrousel la remplit (issue #28). Sans
    // appel, la scène seule. Ses contacts sont lus directement en coordonnées de scène, sans la
    // projection : il est dessiné à plat par-dessus la façade
    void setCarouselArea(const Rect& area) { carouselArea_ = area; hasCarouselArea_ = true; }
    CarouselGeometry carouselGeometry() const;

    // Commande visée (« next », « mute »…), « slider », « lcd » ; vide : rien
    // Ligne de l'afficheur touchée (0 : la sélectionnée, n : la n-ième suivante, -1 : aucune)
    int lcdRow(Point plane) const;
    std::string hitTest(Point screen, const cdpusb::UsbView& view,
                        const SurfaceProjection& projection) const;

    bool pointerActive() const { return active_; }
    // Le curseur est tenu : le volume suit le geste
    bool sliderHeld() const { return sliderHeld_; }

private:
    bool commandEnabled(const std::string& command, const cdpusb::UsbView& view) const;
    // La liste peut-elle défiler d'une ligne (step > 0 : vers le bas) à partir de `scroll`
    bool queueCanScroll(const Element& queue, const cdpusb::UsbView& view, int scroll, int step) const;

    const FacadeLayout& layout_;
    Rect carouselArea_;
    bool hasCarouselArea_{false};
    bool active_{false};
    std::string pressed_;       // commande enfoncée
    bool sliderHeld_{false};
    float dragStartY_{0};
    int dragStartVolume_{0};
    bool queueHeld_{false};     // un doigt (ou la souris) fait défiler la liste des pistes
    float queueLastY_{0};
    float queueCarry_{0};
    int queueScroll_{0};
    // Carrousel (issue #25) : un glissement horizontal fait tourner les pochettes, un toucher
    // sans glissement vaut un appui sur la cible
    bool carouselHeld_{false};
    bool carouselMoved_{false};
    float carouselLastX_{0};
    float carouselCarry_{0};
    // Derniers points du glissement (temps en ms, abscisse) : vitesse au relâchement (inertie)
    struct Sample {
        double at;
        float x;
    };
    std::vector<Sample> carouselSamples_;
    std::function<double()> clock_;
    void carouselDrag(float x, Inputs& out);
};

// Position verticale du centre de la poignée pour un volume (100 en haut)
float sliderKnobCenterY(const SliderLayout& slider, int volume);
// Rainure horizontale (Android) : abscisse du centre de la poignée
float sliderKnobCenterX(const SliderLayout& slider, int volume);
// Volume correspondant à un déplacement vertical de la poignée
int volumeFromTravel(const SliderLayout& slider, int startVolume, float deltaY);

} // namespace usbsurf
