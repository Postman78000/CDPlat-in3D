#include "surface.h"

#include "../../../core/font5x7.h"

#include <algorithm>
#include <cmath>

#ifdef _MSC_VER
#pragma warning(push, 0)
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include <stb_truetype.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace cdp3d {

void Surface::reset(float logicalWidth, float logicalHeight, float scale) {
    logicalWidth_ = logicalWidth;
    logicalHeight_ = logicalHeight;
    scale_ = scale;
    width_ = std::max(1, static_cast<int>(std::lround(logicalWidth * scale)));
    height_ = std::max(1, static_cast<int>(std::lround(logicalHeight * scale)));
    pixels_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4, 0);
}

void Surface::clear() {
    std::fill(pixels_.begin(), pixels_.end(), uint8_t{0});
}

Rgba Surface::pixel(int x, int y) const {
    const size_t at = (static_cast<size_t>(y) * width_ + x) * 4;
    return {pixels_[at], pixels_[at + 1], pixels_[at + 2], pixels_[at + 3]};
}

void Surface::blend(int x, int y, Rgba color, float coverage) {
    if (x < 0 || y < 0 || x >= width_ || y >= height_ || coverage <= 0) {
        return;
    }
    const float source = std::min(coverage, 1.0f) * color.a / 255.0f;
    uint8_t* p = &pixels_[(static_cast<size_t>(y) * width_ + x) * 4];
    const float below = p[3] / 255.0f * (1.0f - source);
    const float alpha = source + below;
    if (alpha <= 0) {
        return;
    }
    const uint8_t in[3] = {color.r, color.g, color.b};
    for (int c = 0; c < 3; ++c) {
        p[c] = static_cast<uint8_t>((in[c] * source + p[c] * below) / alpha + 0.5f);
    }
    p[3] = static_cast<uint8_t>(alpha * 255.0f + 0.5f);
}

void Surface::fillRect(float x, float y, float w, float h, Rgba color, float radius) {
    const float left = x * scale_;
    const float top = y * scale_;
    const float right = (x + w) * scale_;
    const float bottom = (y + h) * scale_;
    const float r = std::min({radius * scale_, (right - left) / 2, (bottom - top) / 2});
    const int x0 = std::max(0, static_cast<int>(std::floor(left)));
    const int y0 = std::max(0, static_cast<int>(std::floor(top)));
    const int x1 = std::min(width_, static_cast<int>(std::ceil(right)));
    const int y1 = std::min(height_, static_cast<int>(std::ceil(bottom)));
    for (int py = y0; py < y1; ++py) {
        const float coverY = std::min<float>(bottom, py + 1.0f) - std::max<float>(top, static_cast<float>(py));
        for (int px = x0; px < x1; ++px) {
            float cover = coverY * (std::min<float>(right, px + 1.0f) -
                                    std::max<float>(left, static_cast<float>(px)));
            if (r > 0.5f) {
                const float cx = px + 0.5f;
                const float cy = py + 0.5f;
                const float dx = std::max({left + r - cx, cx - (right - r), 0.0f});
                const float dy = std::max({top + r - cy, cy - (bottom - r), 0.0f});
                if (dx > 0 && dy > 0) {
                    cover *= std::clamp(r - std::sqrt(dx * dx + dy * dy) + 0.5f, 0.0f, 1.0f);
                }
            }
            blend(px, py, color, cover);
        }
    }
}

namespace lcd {

namespace {

// rows : motif de `columns` bits par ligne
void drawPattern(Surface& surface, const uint8_t* rows, int columns, int x, int y,
                 const Config& cfg, Rgba color) {
    const int size = scaledDotSize(cfg);
    const int step = size + scaledDotGap(cfg);
    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < columns; ++col) {
            if (rows[row] & (1 << (columns - 1 - col))) {
                surface.fillRect(static_cast<float>(x + col * step),
                                 static_cast<float>(y + row * step), static_cast<float>(size),
                                 static_cast<float>(size), color, size * cfg.dotRounding);
            }
        }
    }
}

const uint8_t kLinkIcon[7] = {0b0110110, 0b1001001, 0b1000001, 0b0111110,
                              0b1000001, 0b1001001, 0b0110110};

} // namespace

// Math.round de JavaScript pour des valeurs positives
int scaledDotSize(const Config& cfg) { return std::max(1, static_cast<int>(cfg.dotSize * 1.5 + 0.5)); }
int scaledDotGap(const Config& cfg) { return std::max(0, static_cast<int>(cfg.dotGap * 1.5 + 0.5)); }
int glyphWidth(const Config& cfg) { return 5 * scaledDotSize(cfg) + 4 * scaledDotGap(cfg); }
int glyphHeight(const Config& cfg) { return 7 * scaledDotSize(cfg) + 6 * scaledDotGap(cfg); }

int textWidth(const std::string& text, const Config& cfg) {
    if (text.empty()) {
        return 0;
    }
    const int spacing = cfg.charGap + scaledDotSize(cfg);
    return static_cast<int>(text.size()) * (glyphWidth(cfg) + spacing) - spacing;
}

int scrollX(const std::string& text, int width, long long tick, bool scrolling, const Config& cfg) {
    const int total = textWidth(text, cfg);
    const int areaWidth = static_cast<int>(width * 0.8);
    const int areaX = (width - areaWidth) / 2;
    if (scrolling) {
        const long long period = std::max(1, total + areaWidth);
        return areaX + areaWidth - static_cast<int>((tick * cfg.scrollSpeedPx) % period);
    }
    return areaX + (areaWidth - total) / 2;
}

void drawText(Surface& surface, const std::string& text, int x, int y, const Config& cfg) {
    const int size = scaledDotSize(cfg);
    const int step = size + scaledDotGap(cfg);
    const float limit = surface.logicalWidth() * surface.scale();
    int cursor = x;
    for (const char c : text) {
        const unsigned char code = static_cast<unsigned char>(c);
        if (code >= 0x20 && code <= 0x7e && cursor + glyphWidth(cfg) >= 0 && cursor < limit) {
            drawPattern(surface, kFont5x7[code - 0x20], 5, cursor, y, cfg, cfg.color);
        }
        cursor += glyphWidth(cfg) + cfg.charGap;
        if (cfg.drawSeparators) {
            for (int row = 0; row < 7; ++row) {
                surface.fillRect(static_cast<float>(cursor), static_cast<float>(y + row * step),
                                 static_cast<float>(size), static_cast<float>(size),
                                 Rgba{0, 0, 0, 255});
            }
        }
        cursor += size;
    }
}

void renderScroll(Surface& surface, const std::string& text, long long tick, bool scrolling,
                  const Config& cfg) {
    if (textWidth(text, cfg) <= 0) {
        return;
    }
    const int width = static_cast<int>(surface.logicalWidth());
    const int height = static_cast<int>(surface.logicalHeight());
    const int y = (height - glyphHeight(cfg)) / 2 + 8;
    drawText(surface, text, scrollX(text, width, tick, scrolling, cfg), y, cfg);
}

void renderLine(Surface& surface, const std::string& text, bool connected, const Config& cfg) {
    const int total = textWidth(text, cfg);
    if (total <= 0) {
        return;
    }
    const int width = static_cast<int>(surface.logicalWidth());
    const int height = static_cast<int>(surface.logicalHeight());
    const int iconWidth = connected ? 7 * scaledDotSize(cfg) + 6 * scaledDotGap(cfg) + 10 : 0;
    const int available = std::max(0, width - iconWidth);
    const int x = (available - total) / 2 + iconWidth;
    const int y = (height - glyphHeight(cfg)) / 2 + 6;
    if (connected) {
        drawPattern(surface, kLinkIcon, 7, 6, y, cfg, Rgba{60, 255, 60, 255});
    }
    drawText(surface, text, x, y, cfg);
}

} // namespace lcd

struct TrueTypeFont::Impl {
    stbtt_fontinfo info{};
    bool loaded{false};
};

TrueTypeFont::TrueTypeFont() : impl_(new Impl) {}
TrueTypeFont::~TrueTypeFont() { delete impl_; }

bool TrueTypeFont::load(const unsigned char* data) {
    impl_->loaded = stbtt_InitFont(&impl_->info, data, stbtt_GetFontOffsetForIndex(data, 0)) != 0;
    return impl_->loaded;
}

float TrueTypeFont::textWidth(const std::string& text, float size, float letterSpacing) const {
    if (!impl_->loaded || text.empty()) {
        return 0;
    }
    const float scale = stbtt_ScaleForMappingEmToPixels(&impl_->info, size);
    float width = 0;
    for (const char c : text) {
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&impl_->info, static_cast<unsigned char>(c), &advance, &bearing);
        width += advance * scale + letterSpacing;
    }
    return width - letterSpacing;
}

void TrueTypeFont::draw(Surface& surface, const std::string& text, float x, float centerY,
                        float size, Rgba color, float letterSpacing) const {
    if (!impl_->loaded) {
        return;
    }
    const float zoom = surface.scale();
    const float scale = stbtt_ScaleForMappingEmToPixels(&impl_->info, size * zoom);
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBitmapBox(&impl_->info, 'H', scale, scale, &x0, &y0, &x1, &y1);
    const int baseline = static_cast<int>(std::lround(centerY * zoom - (y0 + y1) / 2.0f));
    float pen = x * zoom;
    std::vector<unsigned char> bitmap;
    for (const char c : text) {
        const int code = static_cast<unsigned char>(c);
        stbtt_GetCodepointBitmapBox(&impl_->info, code, scale, scale, &x0, &y0, &x1, &y1);
        const int w = x1 - x0;
        const int h = y1 - y0;
        if (w > 0 && h > 0) {
            bitmap.assign(static_cast<size_t>(w) * h, 0);
            stbtt_MakeCodepointBitmap(&impl_->info, bitmap.data(), w, h, w, scale, scale, code);
            const int left = static_cast<int>(std::lround(pen)) + x0;
            for (int row = 0; row < h; ++row) {
                for (int col = 0; col < w; ++col) {
                    surface.blend(left + col, baseline + y0 + row, color,
                                  bitmap[static_cast<size_t>(row) * w + col] / 255.0f);
                }
            }
        }
        int advance = 0;
        int bearing = 0;
        stbtt_GetCodepointHMetrics(&impl_->info, code, &advance, &bearing);
        pen += advance * scale + letterSpacing * zoom;
    }
}

} // namespace cdp3d
