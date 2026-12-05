#include "texgen.h"
#include "geometry.h"
#include "ui_assets.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace cdp3d {

namespace {

constexpr float kPi = 3.14159265358979f;

float hash(uint32_t x, uint32_t y, uint32_t seed) {
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffffff) / 16777215.0f;
}

float smooth(float t) { return t * t * (3 - 2 * t); }

// Bruit de valeur périodique : (x, y) en cellules, période en cellules
float valueNoise(float x, float y, int periodX, int periodY, uint32_t seed) {
    const int xi = static_cast<int>(std::floor(x));
    const int yi = static_cast<int>(std::floor(y));
    const float fx = smooth(x - xi);
    const float fy = smooth(y - yi);
    const auto at = [&](int ix, int iy) {
        const int wx = ((ix % periodX) + periodX) % periodX;
        const int wy = ((iy % periodY) + periodY) % periodY;
        return hash(static_cast<uint32_t>(wx), static_cast<uint32_t>(wy), seed);
    };
    const float a = at(xi, yi) + (at(xi + 1, yi) - at(xi, yi)) * fx;
    const float b = at(xi, yi + 1) + (at(xi + 1, yi + 1) - at(xi, yi + 1)) * fx;
    return a + (b - a) * fy;
}

uint8_t toByte(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

// Rayure à la coordonnée `across` (en travers) et `along` (le long), dans 0..1
float scratch(float across, float along, int size, uint32_t seed) {
    const int fine = size / 2;
    const float a = valueNoise(across * fine, along * 6, fine, 6, seed);
    const float b = valueNoise(across * (fine / 4), along * 3, fine / 4, 3, seed + 1);
    const float c = valueNoise(across * size, along * 24, size, 24, seed + 2);
    return a * 0.5f + b * 0.3f + c * 0.2f;
}

// ---------------------------------------------------------------- icônes
// Les icônes sont définies par leur distance signée, dans le carré [-1, 1]
// (y vers le bas). Négatif : intérieur de la forme.

struct Vec {
    float x, y;
};

float segment(Vec p, Vec a, Vec b, float thickness) {
    const float abx = b.x - a.x, aby = b.y - a.y;
    const float t = std::clamp(((p.x - a.x) * abx + (p.y - a.y) * aby) /
                                   std::max(1e-6f, abx * abx + aby * aby),
                               0.0f, 1.0f);
    const float dx = p.x - a.x - abx * t, dy = p.y - a.y - aby * t;
    return std::sqrt(dx * dx + dy * dy) - thickness;
}

float box(Vec p, float cx, float cy, float halfW, float halfH, float radius) {
    const float dx = std::abs(p.x - cx) - (halfW - radius);
    const float dy = std::abs(p.y - cy) - (halfH - radius);
    const float ox = std::max(dx, 0.0f), oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - radius;
}

// Triangle plein ; sommets dans le sens horaire à l'écran
float triangle(Vec p, Vec a, Vec b, Vec c) {
    const Vec v[3] = {a, b, c};
    float distance = 1e9f;
    bool inside = true;
    for (int i = 0; i < 3; ++i) {
        const Vec s = v[i], e = v[(i + 1) % 3];
        distance = std::min(distance, segment(p, s, e, 0));
        inside = inside && ((e.x - s.x) * (p.y - s.y) - (e.y - s.y) * (p.x - s.x)) >= 0;
    }
    return (inside ? -distance : distance) - 0.03f;
}

float usbGlyph(Vec p);
float speaker(Vec p);

float iconDistance(int index, Vec p) {
    switch (index) {
        case 0:   // play
            return triangle(p, {-0.50f, -0.68f}, {0.68f, 0.0f}, {-0.50f, 0.68f});
        case 1:   // stop
            return box(p, 0, 0, 0.56f, 0.56f, 0.07f);
        case 2:   // previous
            return std::min({box(p, -0.66f, 0, 0.10f, 0.54f, 0.04f),
                             triangle(p, {-0.52f, 0.0f}, {0.12f, -0.54f}, {0.12f, 0.54f}),
                             triangle(p, {0.12f, 0.0f}, {0.74f, -0.54f}, {0.74f, 0.54f})});
        case 3:   // next
            return iconDistance(2, {-p.x, p.y});
        case 4:   // eject
            return std::min(triangle(p, {0.0f, -0.66f}, {0.68f, 0.16f}, {-0.68f, 0.16f}),
                            box(p, 0, 0.52f, 0.68f, 0.13f, 0.04f));
        case 5: { // power : anneau ouvert en haut et barre verticale
            const float ring = std::abs(std::sqrt(p.x * p.x + (p.y - 0.06f) * (p.y - 0.06f)) -
                                        0.60f) - 0.095f;
            const float gap = box(p, 0, -0.55f, 0.27f, 0.35f, 0.0f);
            return std::min(std::max(ring, -gap), segment(p, {0, -0.72f}, {0, -0.04f}, 0.095f));
        }
        case 6: { // bluetooth
            const float t = 0.085f;
            return std::min({segment(p, {0.0f, -0.74f}, {0.0f, 0.74f}, t),
                             segment(p, {0.0f, -0.74f}, {0.40f, -0.36f}, t),
                             segment(p, {0.40f, -0.36f}, {-0.40f, 0.36f}, t),
                             segment(p, {0.0f, 0.74f}, {0.40f, 0.36f}, t),
                             segment(p, {0.40f, 0.36f}, {-0.40f, -0.36f}, t)});
        }
        case 8:   // usb : symbole de la liaison
            return usbGlyph(p);
        case 7: { // tuner : antenne et deux paires d'ondes
            float d = std::min({segment(p, {0.0f, -0.1f}, {-0.30f, 0.70f}, 0.07f),
                                segment(p, {0.0f, -0.1f}, {0.30f, 0.70f}, 0.07f),
                                std::sqrt(p.x * p.x + (p.y + 0.18f) * (p.y + 0.18f)) - 0.14f});
            const float angle = std::atan2(std::abs(p.y + 0.18f), std::abs(p.x));
            const float radius = std::sqrt(p.x * p.x + (p.y + 0.18f) * (p.y + 0.18f));
            if (angle < 0.8f) {
                d = std::min({d, std::abs(radius - 0.42f) - 0.065f,
                              std::abs(radius - 0.70f) - 0.065f});
            }
            return d;
        }
        case 9: { // son : haut-parleur et deux ondes
            float d = speaker(p);
            const float x = p.x + 0.05f;
            if (std::atan2(std::abs(p.y), x) < 0.85f) {
                const float radius = std::sqrt(x * x + p.y * p.y);
                d = std::min({d, std::abs(radius - 0.40f) - 0.07f,
                              std::abs(radius - 0.74f) - 0.07f});
            }
            return d;
        }
        case 10:  // muet : haut-parleur et croix
            return std::min({speaker(p), segment(p, {0.28f, -0.26f}, {0.78f, 0.26f}, 0.08f),
                             segment(p, {0.28f, 0.26f}, {0.78f, -0.26f}, 0.08f)});
        default:
            return 1.0f;
    }
}

} // namespace

namespace {

// Symbole USB : tige, tête en triangle, rond au pied, branches terminées par un rond et un carré
float usbGlyph(Vec p) {
    const float t = 0.065f;
    const float stem = segment(p, {0.0f, 0.62f}, {0.0f, -0.62f}, t);
    const float head = triangle(p, {0.0f, -0.86f}, {0.17f, -0.58f}, {-0.17f, -0.58f});
    const float foot = std::sqrt(p.x * p.x + (p.y - 0.62f) * (p.y - 0.62f)) - 0.13f;
    const float left = std::min({segment(p, {0.0f, 0.20f}, {-0.36f, 0.0f}, t),
                                 segment(p, {-0.36f, 0.0f}, {-0.36f, -0.26f}, t),
                                 std::abs(std::sqrt((p.x + 0.36f) * (p.x + 0.36f) + (p.y + 0.36f) * (p.y + 0.36f)) -
                                          0.10f) - 0.05f});
    const float right = std::min({segment(p, {0.0f, -0.10f}, {0.34f, -0.30f}, t),
                                  segment(p, {0.34f, -0.30f}, {0.34f, -0.38f}, t),
                                  box(p, 0.34f, -0.44f, 0.095f, 0.095f, 0.0f)});
    return std::min({stem, head, foot, left, right});
}

float disk(Vec p, float cx, float cy, float radius) {
    return std::sqrt((p.x - cx) * (p.x - cx) + (p.y - cy) * (p.y - cy)) - radius;
}

// Haut-parleur : corps et pavillon
float speaker(Vec p) {
    return std::min({box(p, -0.52f, 0, 0.18f, 0.28f, 0.04f),
                     triangle(p, {-0.50f, 0.0f}, {0.05f, -0.58f}, {0.05f, 0.58f})});
}

// Icônes du tuner, dans l'ordre de kRadioIcons
float radioDistance(int index, Vec p) {
    switch (index) {
        case 0: {   // pays : globe
            const float radius = std::sqrt(p.x * p.x + p.y * p.y);
            float d = std::abs(radius - 0.66f) - 0.07f;
            // Méridien en ellipse, méridien central et trois parallèles
            const float ellipse = std::sqrt(p.x * p.x / 0.09f + p.y * p.y / 0.4356f) - 1.0f;
            d = std::min(d, std::abs(ellipse) * 0.28f - 0.05f);
            const float lines = std::min({std::abs(p.y) - 0.05f, std::abs(p.y - 0.34f) - 0.045f,
                                          std::abs(p.y + 0.34f) - 0.045f,
                                          std::abs(p.x) - 0.045f});
            return std::min(d, std::max(lines, radius - 0.66f));
        }
        case 1:   // disque
            return std::min(std::abs(disk(p, 0, 0, 0.64f)) - 0.08f,
                            std::abs(disk(p, 0, 0, 0.20f)) - 0.07f);
        case 2: return iconDistance(2, p);
        case 3: return iconDistance(3, p);
        case 4:   // lecture ou pause
            return std::min({triangle(p, {-0.72f, -0.60f}, {0.14f, 0.0f}, {-0.72f, 0.60f}),
                             box(p, 0.38f, 0, 0.10f, 0.57f, 0.03f),
                             box(p, 0.70f, 0, 0.10f, 0.57f, 0.03f)});
        case 5: return radioDistance(4, p);   // lecture : même gravure que lecture/pause
        case 6: return iconDistance(1, p);
        case 7: return iconDistance(9, p);   // son
        case 8: return iconDistance(10, p);  // muet
        case 9: return iconDistance(5, p);
        case 10: return usbGlyph(p);
        case 11: return iconDistance(6, p);   // bluetooth
        default: return 1.0f;
    }
}

const char* const kRadioIcons[] = {"globe", "disc",    "previous",    "next", "playpause",
                                   "play",  "stop",    "speaker",     "speaker_off",
                                   "power", "usb",     "bluetooth"};

// Atlas de gravures à partir de distances signées. R : masque, G et B : normale,
// A : halo
template <typename Distance>
ImageData engravedAtlas(int cellSize, int columns, int rows, Distance distanceOf) {
    ImageData image;
    image.resize(cellSize * columns, cellSize * rows);
    // L'icône occupe 76 % de la case, le reste est réservé au halo
    const float unit = cellSize * 0.38f;
    std::vector<float> distance(static_cast<size_t>(cellSize) * cellSize);
    for (int icon = 0; icon < columns * rows; ++icon) {
        for (int y = 0; y < cellSize; ++y) {
            for (int x = 0; x < cellSize; ++x) {
                const Vec p{(x + 0.5f - cellSize / 2.0f) / unit,
                            (y + 0.5f - cellSize / 2.0f) / unit};
                distance[static_cast<size_t>(y) * cellSize + x] = distanceOf(icon, p) * unit;
            }
        }
        // Gravure : profil biseauté sur 3 pixels
        const auto depth = [&](int x, int y) {
            x = std::clamp(x, 0, cellSize - 1);
            y = std::clamp(y, 0, cellSize - 1);
            const float d = distance[static_cast<size_t>(y) * cellSize + x];
            return -std::clamp(-d / 3.0f + 0.5f, 0.0f, 1.0f);
        };
        const int left = (icon % columns) * cellSize;
        const int top = (icon / columns) * cellSize;
        for (int y = 0; y < cellSize; ++y) {
            for (int x = 0; x < cellSize; ++x) {
                const float d = distance[static_cast<size_t>(y) * cellSize + x];
                // Filtre de Sobel
                const float gx = depth(x + 1, y - 1) + 2 * depth(x + 1, y) + depth(x + 1, y + 1) -
                                 depth(x - 1, y - 1) - 2 * depth(x - 1, y) - depth(x - 1, y + 1);
                const float gy = depth(x - 1, y + 1) + 2 * depth(x, y + 1) + depth(x + 1, y + 1) -
                                 depth(x - 1, y - 1) - 2 * depth(x, y - 1) - depth(x + 1, y - 1);
                const float scale = 0.55f;
                const float nx = -gx * scale;
                const float ny = gy * scale;   // y de l'image vers le bas, normale vers le haut
                const float length = std::sqrt(nx * nx + ny * ny + 1);
                uint8_t* p = image.at(left + x, top + y);
                p[0] = toByte(0.5f - d);
                p[1] = toByte(0.5f + 0.5f * nx / length);
                p[2] = toByte(0.5f + 0.5f * ny / length);
                const float spread = cellSize * 0.10f;
                const float glow = std::clamp(1.0f - std::max(d, 0.0f) / spread, 0.0f, 1.0f);
                p[3] = toByte(glow * glow);
            }
        }
    }
    return image;
}

} // namespace

int radioIconIndex(const std::string& name) { return packIconIndex("tuner", name); }

ImageData radioIconAtlas(int cellSize) {
    return engravedAtlas(cellSize, kRadioIconColumns, kRadioIconRows, radioDistance);
}

namespace {

const char* const kUsbIcons[] = {"previous", "next", "playpause", "stop",    "source",   "power",
                                 "bluetooth", "tuner", "disc",     "speaker", "speaker_off"};

// Dossier (contour et languette) surmonté d'un connecteur USB
float sourceIcon(Vec p) {
    const float folder = std::min(std::abs(box(p, -0.12f, 0.22f, 0.62f, 0.40f, 0.07f)) - 0.075f,
                                  std::abs(box(p, -0.52f, -0.24f, 0.22f, 0.12f, 0.04f)) - 0.075f);
    // Connecteur : boîtier plein et deux broches
    const float plug = std::min({box(p, 0.46f, -0.38f, 0.22f, 0.28f, 0.03f),
                                 box(p, 0.40f, -0.78f, 0.05f, 0.14f, 0.0f),
                                 box(p, 0.52f, -0.78f, 0.05f, 0.14f, 0.0f)});
    return std::min(folder, plug);
}

float usbDistance(int index, Vec p) {
    switch (index) {
        case 0: return iconDistance(2, p);
        case 1: return iconDistance(3, p);
        case 2: return radioDistance(4, p);
        case 3: return iconDistance(1, p);
        case 4: return sourceIcon(p);
        case 5: return iconDistance(5, p);
        case 6: return iconDistance(6, p);
        case 7: return iconDistance(7, p);
        case 8: return radioDistance(1, p);
        case 9: return radioDistance(7, p);
        case 10: return radioDistance(8, p);
        default: return 1.0f;
    }
}

} // namespace

int usbIconIndex(const std::string& name) { return packIconIndex("usb", name); }

ImageData usbIconAtlas(int cellSize) {
    return engravedAtlas(cellSize, kUsbIconColumns, kUsbIconRows, usbDistance);
}

ImageData blurredRect(bool white) {
    ImageData image;
    image.resize(64, 64);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float half = white ? 1.0f : 16.0f;
            const float dx = std::max(std::abs(x + 0.5f - 32) - half, 0.0f);
            const float dy = std::max(std::abs(y + 0.5f - 32) - half, 0.0f);
            const float t =
                std::clamp(1 - std::sqrt(dx * dx + dy * dy) / (white ? 30.0f : 15.0f), 0.0f, 1.0f);
            uint8_t* p = image.at(x, y);
            p[0] = p[1] = p[2] = white ? 255 : 0;
            p[3] = static_cast<uint8_t>(t * t * 255);
        }
    }
    return image;
}

ImageData roundGlow() {
    ImageData image;
    image.resize(64, 64);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float d = std::hypot(x + 0.5f - 32, y + 0.5f - 32) / 32;
            const float t = std::clamp(1 - d, 0.0f, 1.0f);
            uint8_t* p = image.at(x, y);
            p[0] = p[1] = p[2] = 255;
            p[3] = static_cast<uint8_t>(std::min(1.0f, t * 2.2f) * 255);
        }
    }
    return image;
}

ImageData brushedMetal(int size, bool concentric, uint32_t seed) {
    ImageData image;
    image.resize(size, size);
    std::vector<float> height(static_cast<size_t>(size) * size);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float u = static_cast<float>(x) / size;
            const float v = static_cast<float>(y) / size;
            float across = v;
            float along = u;
            if (concentric) {
                const float dx = u - 0.5f, dy = v - 0.5f;
                across = std::sqrt(dx * dx + dy * dy);
                along = std::atan2(dy, dx) / (2 * kPi) + 0.5f;
            }
            height[static_cast<size_t>(y) * size + x] = scratch(across, along, size, seed);
        }
    }
    const auto h = [&](int x, int y) {
        return height[static_cast<size_t>((y + size) % size) * size + (x + size) % size];
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            // Pente mesurée en travers des rayures
            float slope = h(x, y + 1) - h(x, y - 1);
            if (concentric) {
                const float dx = x + 0.5f - size / 2.0f, dy = y + 0.5f - size / 2.0f;
                const float length = std::max(1.0f, std::sqrt(dx * dx + dy * dy));
                slope = (h(x + 1, y) - h(x - 1, y)) * dx / length +
                        (h(x, y + 1) - h(x, y - 1)) * dy / length;
            }
            uint8_t* p = image.at(x, y);
            p[0] = toByte(0.5f + (h(x, y) - 0.5f) * 0.9f);
            p[1] = toByte(0.5f + slope * 1.2f);
            p[2] = toByte(0.5f + (hash(x / 3, y, seed + 7) - 0.5f) * 0.25f);
            p[3] = 255;
        }
    }
    return image;
}

ImageData matcap(int size) {
    ImageData image;
    image.resize(size, size);
    const auto dot = [](float ax, float ay, float az, float bx, float by, float bz) {
        return std::max(0.0f, ax * bx + ay * by + az * bz);
    };
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float nx = (x + 0.5f) / size * 2 - 1;
            float ny = (y + 0.5f) / size * 2 - 1;   // y de la normale : vers le haut
            const float planar = nx * nx + ny * ny;
            if (planar > 1) {
                nx /= std::sqrt(planar);
                ny /= std::sqrt(planar);
            }
            const float nz = std::sqrt(std::max(0.0f, 1 - nx * nx - ny * ny));
            // Lumière principale en haut à gauche, lumière d'appoint à droite
            const float key = dot(nx, ny, nz, -0.42f, 0.57f, 0.71f);
            const float fill = dot(nx, ny, nz, 0.80f, -0.10f, 0.59f);
            const float diffuse = 0.34f + 0.52f * key + 0.14f * fill + 0.10f * ny;
            const float highlight = std::pow(dot(nx, ny, nz, -0.24f, 0.34f, 0.91f), 28.0f);
            uint8_t* p = image.at(x, y);
            p[0] = toByte(diffuse * 0.92f);
            p[1] = toByte(diffuse * 0.90f);
            p[2] = toByte(diffuse * 0.87f);
            p[3] = toByte(highlight);
        }
    }
    return image;
}

ImageData facadeOcclusion(int width, int height, const std::vector<Opening>& openings) {
    ImageData image;
    image.resize(width, height);
    for (int y = 0; y < height; ++y) {
        const float layoutY = (y + 0.5f) * currentFormat().height / height;
        const float worldY = currentFormat().height - layoutY;
        for (int x = 0; x < width; ++x) {
            const float worldX = (x + 0.5f) * currentFormat().width / width;
            float light = 1.0f;
            for (const Opening& o : openings) {
                const float reach = 6 + o.depth;
                const float halfW = o.width / 2 + o.chamfer;
                const float halfH = o.height / 2 + o.chamfer;
                if (std::abs(worldX - o.center.x) > halfW + reach ||
                    std::abs(worldY - o.center.y) > halfH + reach) {
                    continue;
                }
                const Vec p{worldX - o.center.x, worldY - o.center.y};
                const float d = box(p, 0, 0, halfW, halfH, o.radius + o.chamfer);
                if (d >= 0) {
                    // Bord de l'ouverture : plus marqué du côté de l'ombre (dessous)
                    const float side = p.y < 0 ? 0.30f : 0.20f;
                    light = std::min(light, 1.0f - side * (1 - smooth(std::min(1.0f, d / reach))));
                } else if (!o.outsideShadeOnly) {
                    light = std::min(light, 0.55f + 0.30f * smooth(std::min(1.0f, -d / 14.0f)));
                }
            }
            uint8_t* p = image.at(x, y);
            p[0] = p[1] = p[2] = toByte(light);
            p[3] = 255;
        }
    }
    return image;
}

int iconIndex(const std::string& name) { return packIconIndex("cd", name); }

ImageData iconAtlas(int cellSize) {
    // Lecture : même gravure lecture/pause que le lecteur USB et le tuner
    return engravedAtlas(cellSize, kIconColumns, kIconRows, [](int index, Vec p) {
        return index == 0 ? radioDistance(4, p) : iconDistance(index, p);
    });
}

std::vector<std::string> iconSetNames(const std::string& set) {
    static const char* const cd[] = {"play",  "stop",  "previous",  "next",
                                     "eject", "power", "bluetooth", "tuner",
                                     "usb",   "speaker", "speaker_off", "-"};
    std::vector<std::string> names;
    if (set == "cd") {
        names.assign(std::begin(cd), std::end(cd));
    } else if (set == "usb") {
        names.assign(std::begin(kUsbIcons), std::end(kUsbIcons));
    } else if (set == "tuner") {
        names.assign(std::begin(kRadioIcons), std::end(kRadioIcons));
    }
    names.resize(12, "-");   // la case sans icône est gravée « vide »
    return names;
}

} // namespace cdp3d
