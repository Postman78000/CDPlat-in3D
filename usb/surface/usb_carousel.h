#pragma once

// Carrousel des pochettes (issues #25 et #28) : géométrie commune aux façades 3D et 2D, et au test
// des contacts. La pochette centrale est de face ; ses voisines, pivotées vers l'intérieur, reculent
// en perspective de chaque côté. Le carrousel occupe toute la fenêtre : ses coordonnées sont celles
// de la scène (unités de la mise en page), la zone visible de la fenêtre pouvant déborder de la
// scène de chaque côté

#include "usb_layout.h"

#include <string>
#include <vector>

namespace usbsurf {

struct CarouselGeometry {
    Rect panel;            // tout le carrousel (la zone visible de la fenêtre)
    Point center;          // centre de la pochette centrale
    float side{0};         // côté de la pochette centrale
    Rect previous;         // bouton « ‹ »
    Rect next;             // bouton « › »
    float floorY{0};       // ligne du sol sur lequel se reflètent les pochettes
};

// `area` : la zone visible de la fenêtre, en coordonnées de scène
CarouselGeometry carouselGeometry(const Rect& area);
// Sans fenêtre connue : la scène seule
CarouselGeometry carouselGeometry(const FacadeLayout& layout);
// Zone visible d'une fenêtre de `windowWidth` x `windowHeight` pixels dont la scène occupe
// (`offsetX`, `offsetY`) à l'échelle `scale`
Rect visibleArea(float scale, float offsetX, float offsetY, float windowWidth, float windowHeight);

// Les paramètres de la pose, du glissement et des couleurs sont dans appareils/usb/scene.json
// (usbStyle().carousel), communs à la 3D et à la page 2D qui les reçoit avec la mise en page

// Pose d'une pochette à `offset` du centre (négatif : à gauche ; fractionnaire pendant l'animation)
struct CarouselPose {
    Point center;
    float side{0};         // côté avant rotation
    float angleDeg{0};     // rotation autour de l'axe vertical : > 0, la face regarde vers la droite
    float shade{1};        // 1 : pleine lumière ; plus sombre en s'éloignant
    float visibleWidth{0}; // largeur apparente après rotation
    int order{0};          // ordre de dessin : les plus éloignées d'abord
};

CarouselPose carouselPose(const CarouselGeometry& geometry, float offset);

// Pochettes dessinées de chaque côté du centre
constexpr int kCarouselSide = 4;

// Cible d'un contact dans le carrousel : « carousel:previous », « carousel:next »,
// « carousel:item:<décalage> » (0 : la pochette centrale), « carousel » (le fond) ; vide : hors
// du carrousel. `left` et `right` : pochettes présentes de chaque côté
std::string carouselHit(const CarouselGeometry& geometry, Point plane, int left, int right);

// Texte écrit sur le CD vierge : au plus `maxLines` lignes de `maxChars` caractères, coupées aux
// espaces ; la dernière se termine par « … » si le texte ne tient pas
std::vector<std::string> carouselTextLines(const std::string& text, size_t maxChars, size_t maxLines = 2);

} // namespace usbsurf
