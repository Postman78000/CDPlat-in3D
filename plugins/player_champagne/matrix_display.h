#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <cmath>

struct Image {
    int w{0};
    int h{0};
    std::vector<unsigned char> bgra; // BGRA8
};

// 5x7 font for ASCII 0x20-0x7E. Each row is a 5-bit column-major bitmap.
#include "../../core/font5x7.h"

struct MatrixConfig {
    int dotSize{2};           // size of a lit dot in pixels
    int dotGap{1};            // gap between dots
    int charGap{2};           // gap between characters (pixels)
    uint8_t r{60};            // blueish tint (R)
    uint8_t g{120};           // blueish tint (G)
    uint8_t b{255};           // blueish tint (B)
    uint8_t a{255};           // full opacity
    int scrollSpeedPx{2};     // 2 pixels per tick for faster scrolling
    bool drawSeparators{true}; // draw vertical separator dots between characters
};

inline int scaledDotSize(const MatrixConfig& cfg) {
    return std::max(1, static_cast<int>(std::lround(cfg.dotSize * 1.50))); // +20%
}

inline int scaledDotGap(const MatrixConfig& cfg) {
    return std::max(0, static_cast<int>(std::lround(cfg.dotGap * 1.50))); // keep proportions
}

inline int charGapWithSeparator(const MatrixConfig& cfg) {
    const int ds = scaledDotSize(cfg);
    return cfg.charGap + ds; // charGap + 1-column separator (scaled dot width)
}

inline int glyphWidthPx(const MatrixConfig& cfg) {
    const int ds = scaledDotSize(cfg);
    const int dg = scaledDotGap(cfg);
    return 5 * ds + 4 * dg;
}

inline int glyphHeightPx(const MatrixConfig& cfg) {
    const int ds = scaledDotSize(cfg);
    const int dg = scaledDotGap(cfg);
    return 7 * ds + 6 * dg;
}

inline void plotDot(Image& img, int x, int y, uint8_t b, uint8_t g, uint8_t r, uint8_t a) {
    if (x < 0 || y < 0 || x >= img.w || y >= img.h) return;
    size_t idx = static_cast<size_t>(y) * img.w * 4 + static_cast<size_t>(x) * 4;
    img.bgra[idx + 0] = b;
    img.bgra[idx + 1] = g;
    img.bgra[idx + 2] = r;
    img.bgra[idx + 3] = a;
}

inline void drawGlyph(Image& img, char c, int originX, int originY, const MatrixConfig& cfg) {
    if (c < 0x20 || c > 0x7E) return;
    const uint8_t* rows = kFont5x7[c - 0x20];
    const int ds = scaledDotSize(cfg);
    const int dg = scaledDotGap(cfg);
    for (int row = 0; row < 7; ++row) {
        uint8_t bits = rows[row];
        for (int col = 0; col < 5; ++col) {
            if (bits & (1 << (4 - col))) {
                int baseX = originX + col * (ds + dg);
                int baseY = originY + row * (ds + dg);
                for (int dy = 0; dy < ds; ++dy) {
                    for (int dx = 0; dx < ds; ++dx) {
                        plotDot(img, baseX + dx, baseY + dy, cfg.b, cfg.g, cfg.r, cfg.a);
                    }
                }
            }
        }
    }
}

inline void drawVerticalSeparator(Image& img, int x, int y, const MatrixConfig& cfg) {
    const int ds = scaledDotSize(cfg);
    const int dg = scaledDotGap(cfg);
    for (int row = 0; row < 7; ++row) {
        int baseY = y + row * (ds + dg);
        for (int dy = 0; dy < ds; ++dy) {
            for (int dx = 0; dx < ds; ++dx) {
                plotDot(img, x + dx, baseY + dy, 0, 0, 0, 255); // Black separator dots
            }
        }
    }
}

inline Image renderMatrixScroll(const std::string& text, int areaW, int areaH, int tick, int displayZone, bool enableScrolling, const MatrixConfig& cfg = {}) {
    Image img;
    img.w = areaW;
    img.h = areaH;
    img.bgra.assign(static_cast<size_t>(areaW) * areaH * 4, 0); // black background

    (void)displayZone; // Absolute positioning handled by caller
    const int bandY = 0;
    const int bandH = areaH;

    const int gW = glyphWidthPx(cfg);
    const int gH = glyphHeightPx(cfg);
    const int textAreaW = static_cast<int>(areaW * 0.8);
    const int textAreaX = (areaW - textAreaW) / 2;
    const int textY = bandY + (bandH - gH) / 2 + 8;  // +8 pixels descent

    int textWidthPx = 0;
    if (!text.empty()) {
        const int ds = scaledDotSize(cfg);
        textWidthPx = static_cast<int>(text.size()) * (gW + cfg.charGap + ds) - (cfg.charGap + ds);
    }

    if (textWidthPx <= 0) {
        return img;
    }

    int cursorX;
    if (enableScrolling) {
        const int period = textWidthPx + textAreaW;
        const int offset = (tick * cfg.scrollSpeedPx) % period;
        cursorX = textAreaX + textAreaW - offset;
    } else {
        // Center text horizontally when no scrolling
        cursorX = textAreaX + (textAreaW - textWidthPx) / 2;
    }

    for (char c : text) {
        drawGlyph(img, c, cursorX, textY, cfg);
        cursorX += gW + cfg.charGap;
        if (cfg.drawSeparators) {
            drawVerticalSeparator(img, cursorX, textY, cfg);
        }
        cursorX += scaledDotSize(cfg);
    }

    return img;
}
