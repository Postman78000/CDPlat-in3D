#pragma once

// Textures procédurales, générées par le processeur : le résultat est
// identique sur tous les GPU (graine fixe) et testable sans écran.

#include "geometry.h"

#include <cstdint>
#include <string>
#include <vector>

namespace cdp3d {

struct ImageData {
    int width{0};
    int height{0};
    std::vector<uint8_t> rgba;

    void resize(int w, int h) {
        width = w;
        height = h;
        rgba.assign(static_cast<size_t>(w) * h * 4, 0);
    }
    uint8_t* at(int x, int y) { return &rgba[(static_cast<size_t>(y) * width + x) * 4]; }
    const uint8_t* at(int x, int y) const {
        return &rgba[(static_cast<size_t>(y) * width + x) * 4];
    }
};

// Aluminium brossé raccordable. R : luminance (128 = neutre), G : inclinaison
// de la normale en travers des rayures (128 = plane), B : rugosité
ImageData brushedMetal(int size, bool concentric, uint32_t seed);

// Ombre (noire) ou lueur (blanche) : rectangle arrondi flou de 64 x 64
ImageData blurredRect(bool white);
// Halo rond : tache lumineuse circulaire, centre plein, 64 x 64
ImageData roundGlow();

// Matcap d'un studio simple. RVB : éclairage diffus, A : reflet
ImageData matcap(int size);

// Occlusion ambiante de la façade (R), d'après la distance aux ouvertures
ImageData facadeOcclusion(int width, int height, const std::vector<Opening>& openings);

// Atlas des icônes : kIconColumns x kIconRows cases carrées.
// R : masque de la gravure, G et B : normale (x, y) de la gravure, A : halo
constexpr int kIconColumns = 4;
constexpr int kIconRows = 3;
ImageData iconAtlas(int cellSize);
// Case de l'icône d'après commun/icones.json ; -1 si le nom est inconnu
int iconIndex(const std::string& name);
// Noms des icônes de chaque jeu (« cd », « usb », « tuner ») dans l'ordre des cases, tels que
// l'outil export_textures les a gravés ; « - » pour une case sans icône
std::vector<std::string> iconSetNames(const std::string& set);

// Atlas des icônes du lecteur USB, au même format
constexpr int kUsbIconColumns = 4;
constexpr int kUsbIconRows = 3;
ImageData usbIconAtlas(int cellSize);
int usbIconIndex(const std::string& name);

// Atlas des icônes du tuner, au même format
constexpr int kRadioIconColumns = 4;
constexpr int kRadioIconRows = 3;
ImageData radioIconAtlas(int cellSize);
int radioIconIndex(const std::string& name);

} // namespace cdp3d
