#pragma once

// Texte TrueType : polices embarquées (jamais celles du système), avec police de secours pour les
// caractères qu'une police n'a pas (japonais du style E, par exemple)

#include "canvas.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cdpstyle {

class Font {
public:
    // Contenu d'un fichier TTF ou OTF ; faux s'il n'est pas lisible
    bool load(std::vector<uint8_t> data);
    bool valid() const { return info_ != nullptr; }
    // La police elle-même (sans secours) a-t-elle le premier caractère du texte ?
    bool has(const std::string& character) const;
    // Police consultée pour les caractères absents ; elle doit vivre aussi longtemps que celle-ci
    void setFallback(const Font* fallback) { fallback_ = fallback; }

private:
    friend struct TextPainter;
    struct Info;
    struct Glyph {
        int width{0}, height{0}, left{0}, top{0};
        std::vector<uint8_t> coverage;
    };
    std::shared_ptr<Info> info_;
    const Font* fallback_{nullptr};
    mutable std::map<std::pair<int, int>, Glyph> glyphs_;   // (glyphe, taille au quart de pixel)
};

struct TextStyle {
    const Font* font{nullptr};
    float size{16};             // corps en pixels, comme font-size en CSS
    float spacing{0};           // ajouté entre les caractères
    Color color;
};

enum class Align { Left, Center, Right };

// Largeur du texte UTF-8, en pixels
float textWidth(const TextStyle& style, const std::string& text);

// Raccourcit par « … » pour tenir dans la largeur
std::string elide(const TextStyle& style, const std::string& text, float maxWidth);

// Écrit sur une ligne centrée verticalement dans la boîte ; le texte trop long est raccourci.
// `scroll` décale un texte qui défile : il n'est alors pas raccourci, mais coupé aux bords
void drawText(Canvas& canvas, const TextStyle& style, const std::string& text, const Box& box,
              Align align = Align::Left, float scroll = -1);

} // namespace cdpstyle
