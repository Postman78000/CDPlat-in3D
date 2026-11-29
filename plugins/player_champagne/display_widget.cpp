#include "widget.h"
#include "matrix_display.h"
#include <algorithm>

// ============================================================================
// DisplayWidget Implementation
// ============================================================================

void DisplayWidget::render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
    if (!visible_) return;
    alphaBlit(panelImage_, bounds_, framebuffer, fbWidth, fbHeight);
}

void DisplayWidget::alphaBlit(const Image& src, const Rect& dstRect,
                              std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
    const int stride = fbWidth * 4;
    for (int y = 0; y < src.h; ++y) {
        int dy = dstRect.y + y;
        if (dy < 0 || dy >= fbHeight) continue;
        
        for (int x = 0; x < src.w; ++x) {
            int dx = dstRect.x + x;
            if (dx < 0 || dx >= fbWidth) continue;
            
            size_t dstIndex = static_cast<size_t>(dy) * stride + dx * 4;
            size_t srcIndex = static_cast<size_t>(y) * src.w * 4 + x * 4;
            
            unsigned char sa = src.bgra[srcIndex + 3];
            if (sa == 0) continue;
            
            if (sa == 255) {
                framebuffer[dstIndex + 0] = src.bgra[srcIndex + 0];
                framebuffer[dstIndex + 1] = src.bgra[srcIndex + 1];
                framebuffer[dstIndex + 2] = src.bgra[srcIndex + 2];
                framebuffer[dstIndex + 3] = 255;
            } else {
                unsigned char sb = src.bgra[srcIndex + 0];
                unsigned char sg = src.bgra[srcIndex + 1];
                unsigned char sr = src.bgra[srcIndex + 2];
                
                unsigned char db = framebuffer[dstIndex + 0];
                unsigned char dg = framebuffer[dstIndex + 1];
                unsigned char dr = framebuffer[dstIndex + 2];
                
                unsigned char invA = static_cast<unsigned char>(255 - sa);
                framebuffer[dstIndex + 0] = static_cast<unsigned char>((sb * sa + db * invA) / 255);
                framebuffer[dstIndex + 1] = static_cast<unsigned char>((sg * sa + dg * invA) / 255);
                framebuffer[dstIndex + 2] = static_cast<unsigned char>((sr * sa + dr * invA) / 255);
                framebuffer[dstIndex + 3] = 255;
            }
        }
    }
}

// ============================================================================
// MatrixTextDisplay Implementation
// ============================================================================

void MatrixTextDisplay::render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
    if (!visible_) return;
    
    // First render the panel background
    DisplayWidget::render(framebuffer, fbWidth, fbHeight);
    
    // Only render text overlays if enabled
    if (!enabled_) return;
    
    // Calculate overlay area (90% of panel width)
    int overlayW = static_cast<int>(bounds_.w * 0.9);
    
    // Calculate height for each message based on their positions
    // If msg positions are set, use the gap between them; otherwise use half the panel height
    int msg1_height = (msg2_y_ > msg1_y_) ? (msg2_y_ - msg1_y_) : (bounds_.h / 2);
    int msg2_height = (msg2_y_ > msg1_y_) ? (bounds_.y + bounds_.h - msg2_y_) : (bounds_.h / 2);
    
    // Zone 2: top text using msg1 position
    if (!topText_.empty()) {
        Image topImg = renderMatrixScroll(topText_, overlayW, msg1_height, scrollTick_, 2, false, matrixConfig_);
        Rect overlayRect{msg1_x_, msg1_y_, overlayW, msg1_height};
        alphaBlit(topImg, overlayRect, framebuffer, fbWidth, fbHeight);
    }
    
    // Zone 3: bottom text using msg2 position
    if (!bottomText_.empty()) {
        Image bottomImg = renderMatrixScroll(bottomText_, overlayW, msg2_height, scrollTick_, 3, true, matrixConfig_);
        Rect overlayRect{msg2_x_, msg2_y_, overlayW, msg2_height};
        alphaBlit(bottomImg, overlayRect, framebuffer, fbWidth, fbHeight);
    }
}

// ============================================================================
// EqualizerDisplay Implementation
// ============================================================================

void drawEqualizerBars(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight,
                       const std::vector<int>& levels, int columns, int rectangles,
                       int startX, int startY, int areaW, int areaH) {
    const int cols = std::max(1, columns);
    const int rows = std::max(1, rectangles);
    // Use passed areaW and areaH directly as equalizer dimensions
    const int eqW = areaW;
    const int eqH = areaH;
    const int originX = startX;
    const int originY = startY;
    const int colGap = 6;
    const int barGap = 2;
    const int baseColW = (eqW - colGap * (cols - 1)) / cols;
    const int colW = std::max(1, static_cast<int>(baseColW * 0.95f));
    const float barHeightScale = 1.02f;
    const int rawBarH = (eqH - barGap * (rows - 1)) / rows;
    const int barH = std::max(1, static_cast<int>(rawBarH * barHeightScale));
    const int stride = fbWidth * 4;

    auto colorForRow = [](int row, uint8_t& b, uint8_t& g, uint8_t& r) {
        if (row < 6) { b = 255; g = 120; r = 60; }
        else if (row < 10) { b = 0; g = 165; r = 255; }
        else { b = 0; g = 0; r = 255; }
    };

    for (int c = 0; c < cols; ++c) {
        int level = 0;
        if (static_cast<size_t>(c) < levels.size()) {
            level = std::clamp(levels[c], 0, rows);
        }
        int x0 = originX + c * (colW + colGap);
        for (int r = 0; r < rows; ++r) {
            int y0 = originY + eqH - (r + 1) * (barH + barGap) + barGap;
            uint8_t b = 8, g = 10, red = 20; // default off color
            if (r < level) {
                colorForRow(r, b, g, red);
            }
            for (int yy = 0; yy < barH; ++yy) {
                int py = y0 + yy;
                if (py < 0 || py >= fbHeight) continue;
                for (int xx = 0; xx < colW; ++xx) {
                    int px = x0 + xx;
                    if (px < 0 || px >= fbWidth) continue;
                    size_t idx = static_cast<size_t>(py) * stride + px * 4;
                    framebuffer[idx + 0] = b;
                    framebuffer[idx + 1] = g;
                    framebuffer[idx + 2] = red;
                    framebuffer[idx + 3] = 255;
                }
            }
        }
    }
}

Image renderEqualizerImage(const std::vector<int>& levels, int columns, int rectangles, int areaW, int areaH) {
    const int cols = std::max(1, columns);
    const int rows = std::max(1, rectangles);
    const float widthFrac = 0.9f;
    const float heightFrac = 0.8f;
    const int eqW = static_cast<int>(areaW * widthFrac);
    const int eqH = static_cast<int>(areaH * heightFrac);
    // Use area bounds directly as origin (top-left for equalizer display area)
    const int originX = 0;
    const int originY = 0;
    const int colGap = 6;              // wider column separator
    const int barGap = 2;              // larger vertical spacing
    const int baseColW = (eqW - colGap * (cols - 1)) / cols;
    const int colW = std::max(1, static_cast<int>(baseColW * 0.95f)); // narrower columns
    const float barHeightScale = 1.02f; // ~10% taller than previous 0.93f
    const int rawBarH = (eqH - barGap * (rows - 1)) / rows;
    const int barH = std::max(1, static_cast<int>(rawBarH * barHeightScale));

    Image img;
    img.w = areaW;
    img.h = areaH;
    img.bgra.assign(static_cast<size_t>(areaW) * areaH * 4, 0);

    auto colorForRow = [](int row, uint8_t& b, uint8_t& g, uint8_t& r) {
        if (row < 6) { b = 255; g = 120; r = 60; }
        else if (row < 10) { b = 0; g = 165; r = 255; }
        else { b = 0; g = 0; r = 255; }
    };

    for (int c = 0; c < cols; ++c) {
        int level = 0;
        if (static_cast<size_t>(c) < levels.size()) {
            level = std::clamp(levels[c], 0, rows);
        }
        int x0 = originX + c * (colW + colGap);
        for (int r = 0; r < rows; ++r) {
            int y0 = originY + eqH - (r + 1) * (barH + barGap) + barGap;
            uint8_t b = 8, g = 10, red = 20; // default off color
            if (r < level) {
                colorForRow(r, b, g, red);
            }
            for (int yy = 0; yy < barH; ++yy) {
                int py = y0 + yy;
                if (py < 0 || py >= areaH) continue;
                for (int xx = 0; xx < colW; ++xx) {
                    int px = x0 + xx;
                    if (px < 0 || px >= areaW) continue;
                    size_t idx = static_cast<size_t>(py) * areaW * 4 + px * 4;
                    img.bgra[idx + 0] = b;
                    img.bgra[idx + 1] = g;
                    img.bgra[idx + 2] = red;
                    img.bgra[idx + 3] = 255;
                }
            }
        }
    }
    return img;
}

void EqualizerDisplay::render(std::vector<unsigned char>& framebuffer, int fbWidth, int fbHeight) {
    if (!visible_) return;
    
    // First render the panel background
    DisplayWidget::render(framebuffer, fbWidth, fbHeight);
    
    // Only render equalizer bars if enabled
    if (!enabled_) return;
    
    // Draw equalizer bars using configured position or fallback to bounds
    int eqX = (eq_width_ > 0) ? eq_x_ : bounds_.x;
    int eqY = (eq_height_ > 0) ? eq_y_ : bounds_.y;
    int eqW = (eq_width_ > 0) ? eq_width_ : bounds_.w;
    int eqH = (eq_height_ > 0) ? eq_height_ : bounds_.h;
    drawEqualizerBars(framebuffer, fbWidth, fbHeight, eqLevels_, getColumns(), getRectangles(),
                      eqX, eqY, eqW, eqH);
}
