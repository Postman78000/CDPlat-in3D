#pragma once

// Images, icônes et polices de l'interface, lues dans le pack d'interface (jalon J3) :
// commun/textures.json, commun/icones.json, commun/polices.json. Le programme ne calcule plus
// ces images ; l'outil export_textures les a produites, une fois, avec les fonctions de texgen.

#include "gfx.h"
#include "quality.h"
#include "texgen.h"

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace cdp3d {

// JSON du pack (service partagé). false + `error` si le service ou le fichier manque
bool readPackJson(const std::string& logicalPath, nlohmann::json& out, std::string& error);

// Image PNG du pack, décodée en RVBA
bool loadPackImage(const std::string& logicalPath, ImageData& out, std::string& error);

struct PackTexture {
    ImageData image;
    Wrap wrap{Wrap::Clamp};
    bool mipmaps{true};
};
// Texture de commun/textures.json (« brosse », « brosse_ronde », « matcap », « ombre »,
// « halo_rect », « halo_rond »), à la variante de la qualité si le JSON en déclare plusieurs
bool loadPackTexture(const std::string& name, Quality quality, PackTexture& out, std::string& error);

// Unités de la mise en page couvertes par une texture répétée (« echelle » de commun/textures.json,
// EF-TEX-05) ; 0 si le JSON ne la déclare pas
float packTextureScale(const std::string& name);

// Atlas des icônes d'un jeu de commun/icones.json (« cd », « usb », « tuner »), cases de `cell`
// pixels de côté, dans l'ordre du fichier. Image vide + `error` en cas d'échec
ImageData loadIconAtlas(const std::string& set, int columns, int rows, std::string& error);
// Case d'une icône du jeu ; -1 si le nom est inconnu
int packIconIndex(const std::string& set, const std::string& name);

// Police TrueType d'un rôle de commun/polices.json (« fenetre ») : octets à garder vivants tant
// que la police sert
bool loadPackFont(const std::string& role, std::vector<unsigned char>& data, std::string& error);

// Police matricielle 5 x 7 (polices/matrice_5x7.json) : sept lignes de cinq bits par caractère
// ASCII 0x20..0x7E. Lue une fois
const uint8_t* matrixGlyph(unsigned char code);

} // namespace cdp3d
