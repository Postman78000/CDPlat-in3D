#include "text.h"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>

#include <cmath>

namespace cdpstyle {

struct Font::Info {
    std::vector<uint8_t> data;
    stbtt_fontinfo font{};
};

bool Font::load(std::vector<uint8_t> data) {
    info_.reset();
    glyphs_.clear();
    if (data.size() < 12) {
        return false;
    }
    auto info = std::make_shared<Info>();
    info->data = std::move(data);
    const int offset = stbtt_GetFontOffsetForIndex(info->data.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&info->font, info->data.data(), offset)) {
        return false;
    }
    info_ = std::move(info);
    return true;
}

namespace {

// Points de code d'un texte UTF-8 ; un octet invalide donne le caractère de remplacement
std::vector<int> decode(const std::string& text) {
    std::vector<int> points;
    for (size_t i = 0; i < text.size();) {
        const unsigned char lead = text[i];
        const int extra = lead < 0x80 ? 0 : (lead >> 5) == 6 ? 1 : (lead >> 4) == 14 ? 2 : (lead >> 3) == 30 ? 3 : -1;
        if (extra < 0 || i + extra >= text.size()) {
            points.push_back(0xFFFD);
            ++i;
            continue;
        }
        int point = extra == 0 ? lead : lead & (0x3F >> extra);
        for (int k = 1; k <= extra; ++k) {
            point = (point << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        }
        points.push_back(point);
        i += extra + 1;
    }
    return points;
}

} // namespace

bool Font::has(const std::string& character) const {
    const std::vector<int> points = decode(character);
    return info_ && !points.empty() && stbtt_FindGlyphIndex(&info_->font, points.front()) != 0;
}

struct TextPainter {
    struct Placed {
        const Font* font;
        int glyph;
        float advance;
        float scale;
    };

    static Placed place(const TextStyle& style, int point) {
        const Font* font = style.font;
        int glyph = stbtt_FindGlyphIndex(&font->info_->font, point);
        for (const Font* other = font->fallback_; glyph == 0 && other && other->valid(); other = other->fallback_) {
            const int found = stbtt_FindGlyphIndex(&other->info_->font, point);
            if (found != 0) {
                font = other;
                glyph = found;
            }
        }
        const float scale = stbtt_ScaleForMappingEmToPixels(&font->info_->font, style.size);
        int advance = 0, bearing = 0;
        stbtt_GetGlyphHMetrics(&font->info_->font, glyph, &advance, &bearing);
        return {font, glyph, advance * scale + style.spacing, scale};
    }

    static const Font::Glyph& glyph(const Placed& placed, float size) {
        const auto key = std::make_pair(placed.glyph, static_cast<int>(std::lround(size * 4)));
        const auto found = placed.font->glyphs_.find(key);
        if (found != placed.font->glyphs_.end()) {
            return found->second;
        }
        Font::Glyph glyph;
        unsigned char* bitmap = stbtt_GetGlyphBitmap(&placed.font->info_->font, placed.scale, placed.scale,
                                                     placed.glyph, &glyph.width, &glyph.height, &glyph.left, &glyph.top);
        if (bitmap) {
            glyph.coverage.assign(bitmap, bitmap + static_cast<size_t>(glyph.width) * glyph.height);
            stbtt_FreeBitmap(bitmap, nullptr);
        }
        return placed.font->glyphs_.emplace(key, std::move(glyph)).first->second;
    }

    // Distance du haut de la boîte à la ligne de base, le texte étant centré
    static float baseline(const TextStyle& style, const Box& box) {
        int ascent = 0, descent = 0, gap = 0;
        stbtt_GetFontVMetrics(&style.font->info_->font, &ascent, &descent, &gap);
        const float scale = stbtt_ScaleForMappingEmToPixels(&style.font->info_->font, style.size);
        return box.y + (box.h - (ascent - descent) * scale) / 2 + ascent * scale;
    }
};

float textWidth(const TextStyle& style, const std::string& text) {
    if (!style.font || !style.font->valid()) {
        return 0;
    }
    float width = 0;
    for (const int point : decode(text)) {
        width += TextPainter::place(style, point).advance;
    }
    return width > 0 ? width - style.spacing : 0;
}

std::string elide(const TextStyle& style, const std::string& text, float maxWidth) {
    // Demi-pixel de marge : une boîte à la taille exacte du texte ne le coupe pas
    if (textWidth(style, text) <= maxWidth + 0.5f) {
        return text;
    }
    std::string cut = text;
    while (!cut.empty()) {
        // Retire un caractère entier, octets de suite compris
        while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) {
            cut.pop_back();
        }
        if (!cut.empty()) {
            cut.pop_back();
        }
        while (!cut.empty() && cut.back() == ' ') {
            cut.pop_back();
        }
        if (textWidth(style, cut + "…") <= maxWidth) {
            return cut + "…";
        }
    }
    return {};
}

void drawText(Canvas& canvas, const TextStyle& style, const std::string& text, const Box& box, Align align,
              float scroll) {
    if (!style.font || !style.font->valid() || text.empty()) {
        return;
    }
    const bool scrolling = scroll >= 0;
    const std::string shown = scrolling ? text : elide(style, text, box.w);
    const float width = textWidth(style, shown);
    float x = box.x;
    if (scrolling) {
        x -= scroll;
    } else if (align == Align::Center) {
        x += (box.w - width) / 2;
    } else if (align == Align::Right) {
        x += box.w - width;
    }
    const int baseline = static_cast<int>(std::lround(TextPainter::baseline(style, box)));
    const int left = static_cast<int>(std::floor(box.x));
    const int right = static_cast<int>(std::ceil(box.x + box.w));
    for (const int point : decode(shown)) {
        const TextPainter::Placed placed = TextPainter::place(style, point);
        const auto& glyph = TextPainter::glyph(placed, style.size);
        const int gx = static_cast<int>(std::lround(x)) + glyph.left;
        if (!scrolling && !glyph.coverage.empty()) {
            canvas.mask(glyph.coverage.data(), glyph.width, glyph.height, gx, baseline + glyph.top, style.color);
        } else if (scrolling) {
            // Texte qui défile : seules les colonnes contenues dans la boîte
            const int from = std::max(0, left - gx), to = std::min(glyph.width, right - gx);
            if (from < to && !glyph.coverage.empty()) {
                std::vector<uint8_t> part;
                part.reserve(static_cast<size_t>(to - from) * glyph.height);
                for (int row = 0; row < glyph.height; ++row) {
                    const uint8_t* line = glyph.coverage.data() + static_cast<size_t>(row) * glyph.width;
                    part.insert(part.end(), line + from, line + to);
                }
                canvas.mask(part.data(), to - from, glyph.height, gx + from, baseline + glyph.top, style.color);
            }
        }
        x += placed.advance;
    }
}

} // namespace cdpstyle
