#pragma once

// Finitions de la façade : métal brossé champagne (par défaut), argenté ou noir.
// Les textures viennent de ui/images/textures (script brushed_metal.py), lues dans le pack. Choix, par priorité : --finish (variable
// CDPLAT_IN3D_FINISH), fichier écrit à l'installation, champagne.

#include "texgen.h"
#include "types.h"

#include <filesystem>
#include <functional>
#include <string>

namespace cdp3d {

// "champagne", "argent", "noir" (anthracite) ou "acajou" (accepte aussi "argente", "anthracite"), sans tenir compte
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
// Lecteur d'octets d'un fichier de texture, par nom (« metal_brosse_noir_2048.png »)
using BytesReader = std::function<bool(const std::string& name, std::string& bytes)>;
bool loadFinishTextures(const BytesReader& read, Finish finish, int size, bool withNormals,
                        FinishTextures& out, std::string& error);
// Mêmes textures lues dans le pack d'interface, dossier logique `folder` (images/textures)
bool loadPackFinishTextures(const std::string& folder, Finish finish, int size, bool withNormals,
                            FinishTextures& out, std::string& error);
// Dossier des textures de finition dans le pack (EF-TEX-01)
inline constexpr const char* kFinishTextureFolder = "images/textures";

} // namespace cdp3d
