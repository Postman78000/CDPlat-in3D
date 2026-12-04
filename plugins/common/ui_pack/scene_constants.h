#pragma once

// Constantes de scène lues dans commun/scene.json, sans valeur par défaut dans le code.

namespace cdp3d {

// Profondeurs et réglages de scène communs aux appareils (commun/scene.json), en unités de la mise en
// page sauf mention contraire
struct SceneConstants {
    float lcdDepth{};         // enfoncement de la fenêtre de l'afficheur du lecteur de CD
    float coverDepth{};       // enfoncement du cadre de la pochette
    float drawerDepth{};      // enfoncement de l'ouverture du tiroir
    float popupZ{};           // hauteur du plan des fenêtres surgissantes
    float popupDepth{};       // épaisseur d'une fenêtre surgissante du lecteur de CD
    float popupKeyHeight{};   // hauteur d'une touche de fenêtre surgissante
    float sliderZ{};          // plan du curseur de volume du lecteur de CD
    float tickMs{};           // cadence de défilement de l'afficheur du lecteur de CD
    float ringDelayMs{};      // délai avant l'anneau lumineux d'un bouton rond
    float trayLift{};         // relèvement de la gorge du tiroir
};

// Couleur nommée de la scène (commun/scene.json, « couleurs »), composantes de 0 à 1. Nom inconnu :
// noir et message sur la sortie d'erreur
struct SceneColor {
    float r{};
    float g{};
    float b{};
};
SceneColor sceneColor(const char* name);

// Relues si le service partagé change ; valeurs nulles (et message sur la sortie d'erreur) si le
// fichier est absent ou incomplet
const SceneConstants& sceneConstants();

} // namespace cdp3d
