#pragma once

// Finitions de la façade : métal brossé champagne (par défaut), argenté ou noir.
// Les textures viennent de resources/images (script brushed_metal.py), copiées
// dans web/assets/textures. Choix, par priorité : --finish (variable
// CDPLAT_IN3D_FINISH), fichier écrit à l'installation, champagne.

#include "texgen.h"
#include "types.h"

#include <filesystem>
#include <string>

namespace cdp3d {

// "champagne", "argent" ou "noir" (accepte aussi "argente"), sans tenir compte
// des majuscules ni des espaces autour. false : nom inconnu, `finish` inchangé
bool parseFinish(const std::string& name, Finish& finish);
const char* finishName(Finish finish);

// Finition demandée : `requested` s'il est reconnu, sinon le premier mot du
// fichier `installed` s'il est reconnu, sinon champagne
Finish resolveFinish(const std::string& requested, const std::filesystem::path& installed);
// Fichier écrit par l'installeur : finition.txt à côté de l'exécutable
// (Windows), /etc/cdplat-in3d/finition (Linux)
std::filesystem::path installedFinishFile(const std::filesystem::path& executableDir);

// Couleurs qui accompagnent chaque finition
struct FinishStyle {
    Rgb base;          // teinte moyenne (script brushed_metal.py)
    Rgb specular;      // couleur des reflets
    Rgb ink;           // inscription du tiroir
    float inkAlpha;
    Rgb ledOff;        // icônes éteintes des boutons
    float buttonTone;  // éclaircit les boutons noirs, qui se confondraient
    float edgeTone;    // éclaircit le biseau du tiroir : contour visible, tiroir fermé
};
FinishStyle finishStyle(Finish finish);

struct FinishTextures {
    ImageData surface;   // RVB : couleur ; A : rugosité
    ImageData normals;   // carte de normales (vide si non demandée)
    Rgb average;         // couleur moyenne mesurée
};

// Charge les textures de `directory`, réduites à `size` pixels (puissance de 2).
// Première ligne de l'image en bas de la façade : la carte de normales du script
// s'applique alors sans inversion. false : `error` précise la cause
bool loadFinishTextures(const std::filesystem::path& directory, Finish finish, int size,
                        bool withNormals, FinishTextures& out, std::string& error);

} // namespace cdp3d
