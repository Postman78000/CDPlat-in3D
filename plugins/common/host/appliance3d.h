#pragma once

// Appareil dans l'hôte 3D : il traite ses contacts et dessine sa façade. Toutes
// les méthodes sont appelées par le fil graphique, sauf background()

#include "appliance.h"
#include "gles_core/camera.h"
#include "gles_core/quality.h"
#include "gles_core/stack.h"

#include <array>
#include <string>
#include <vector>

namespace cdphost {

class IAppliance3d : public IAppliance {
public:
    virtual bool createGraphics(cdp3d::Quality quality, std::string& error) = 0;
    virtual void destroyGraphics() = 0;

    // Contacts et clavier ; positions en coordonnées de scène
    virtual void pointerDown(cdp3d::Point at, const cdp3d::Camera& camera) = 0;
    virtual void pointerMove(cdp3d::Point at, const cdp3d::Camera& camera) = 0;
    virtual void pointerUp(cdp3d::Point at, const cdp3d::Camera& camera) = 0;
    virtual void pointerCancel() = 0;
    virtual void wheel(cdp3d::Point at, int direction, const cdp3d::Camera& camera) = 0;
    virtual void key(const std::string& name, bool ctrl, bool shift) = 0;
    virtual bool pointerActive() const = 0;
    // Bouton Retour d'Android et fermeture des fenêtres : true si l'appareil a fermé une fenêtre
    // ouverte (recherche, liste, aide), false : rien à fermer, l'hôte traite le Retour
    virtual bool handleBack() { return false; }
    // Commande (« power », « play »...) sous ce point de l'écran, sans l'exécuter ; vide : aucune.
    // Sert, en mode pile, à reconnaître un appui sur le bouton marche d'un appareil en veille
    virtual std::string commandAt(cdp3d::Point at, const cdp3d::Camera& camera) const {
        (void)at;
        (void)camera;
        return {};
    }
    // Couleur de l'afficheur (0..1), reprise par la fenêtre de l'égaliseur
    virtual std::array<float, 3> eqInk() const { return {0.3f, 0.6f, 1.0f}; }
    // true : la façade n'est pas à sa place (animation) ; contacts ignorés
    virtual bool contactsBlocked() const { return false; }

    // Fait avancer la logique et les animations ; true : image à redessiner
    virtual bool update(double nowMs) = 0;
    // true : animation en cours (cadence maximale)
    virtual bool animating(double nowMs) const = 0;
    // true : défilement ou valeur qui évolue (cadence réduite)
    virtual bool needsFrame(double nowMs) const = 0;
    // Image complète, façade vue de face
    virtual void render(const cdp3d::Camera& camera, const cdp3d::Viewport& viewport,
                        double nowMs) = 0;
    // Surcouche sur toute la fenêtre (carrousel des pochettes du lecteur USB, issue #28) : dessinée
    // par l'hôte après la scène, sur la fenêtre entière dont `viewport` donne la place de la scène.
    // Appelée à chaque image de l'appareil affiché, ouverte ou non (la fenêtre a pu changer de
    // taille)
    virtual void drawOverlay(const cdp3d::Viewport& viewport, double nowMs) {
        (void)viewport;
        (void)nowMs;
    }
    // true : la surcouche est ouverte ; elle reçoit tous les contacts, où qu'ils tombent
    virtual bool overlayOpen() const { return false; }
    // Mini-chaîne (§3.13) : points à cadrer et dessin du boîtier et de sa
    // façade, éteinte ou non, dans la pile
    virtual std::vector<glm::vec3> boundingPoints() const = 0;
    virtual void drawInScene(const cdp3d::StackFrame& frame, const cdp3d::Camera& camera,
                             double nowMs) = 0;
    // Séquence de mise sous tension propre à l'appareil, si elle est en cours :
    // la mini-chaîne la suit. false : aucune
    virtual bool ownSequence(double nowMs, float& recoil, bool& returning) const {
        (void)nowMs;
        (void)recoil;
        (void)returning;
        return false;
    }
    // true : la séquence propre se joue sur place, le pivot restant sur l'appareil (insertion de
    // la clé) au lieu d'aller de l'appareil quitté à celui-ci
    virtual bool ownSequenceInPlace() const { return false; }
    // Angles du recul de la séquence propre, s'ils diffèrent de ceux du tiroir CD
    virtual bool ownAngles(float& yawDeg, float& pitchDeg) const {
        (void)yawDeg;
        (void)pitchDeg;
        return false;
    }
    // Texte de diagnostic affiché sur l'image ; vide : aucun
    virtual void setOverlay(const std::string& text) { (void)text; }
    virtual std::string statistics() const = 0;
    virtual bool quitRequested() const = 0;
    // Fil de mise à jour de l'hôte (spectre) ; true : réveiller la boucle
    virtual bool background() { return false; }
};

} // namespace cdphost
