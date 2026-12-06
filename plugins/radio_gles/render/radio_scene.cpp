#include "core/transport_leds.h"
#include "plugins/common/ui_pack/messages.h"
#include "gles_core/scene_colors.h"
#include "radio_scene.h"

#include "../core/radio_gauge.h"
#include "radio/surface/lcd_content.h"
#include "radio/surface/radio_popup.h"

#include "gles_core/anim.h"
#include "gles_core/finish.h"
#include "gles_core/geometry.h"
#include "gles_core/ui_assets.h"
#include "radio/surface/radio_style.h"
#include "gles_core/ui_settings.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <map>

// Copie privée du décodeur pour les logos des stations
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#ifdef _MSC_VER
#pragma warning(push, 0)
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#ifdef _MSC_VER
#pragma warning(pop)
#else
#pragma GCC diagnostic pop
#endif

namespace radio3d {

using cdp3d::KeyPaint;
using cdp3d::Label;
using cdp3d::Mesh;
using cdp3d::Rgba;
using cdp3d::Surface;
using cdp3d::placeRect;
using cdp3d::worldPoint;
using webradio::RadioView;
using webradio::StreamState;

namespace {

glm::vec3 vec(Rgb c) { return {c.r, c.g, c.b}; }

Rgba rgba(glm::vec3 c, float alpha = 1.0f) {
    const auto byte = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return {byte(c.x), byte(c.y), byte(c.z), byte(alpha)};
}

glm::vec4 color4(int r, int g, int b, float a = 1) {
    return {r / 255.0f, g / 255.0f, b / 255.0f, a};
}

// Décalage d'un texte trop long : pause, défilement, pause, retour (§4.8)
float scrollOffset(float overflow, double elapsedMs) {
    if (overflow <= 0) {
        return 0;
    }
    const double travel = overflow / radioStyle().scrollSpeed * 1000.0;
    const double phase = std::fmod(elapsedMs, 2 * radioStyle().scrollPauseMs + travel);
    if (phase < radioStyle().scrollPauseMs) {
        return 0;
    }
    return static_cast<float>(
        std::min(phase - radioStyle().scrollPauseMs, travel) / 1000.0 * radioStyle().scrollSpeed);
}

struct Scroll {
    std::string text;
    double since{0};
    bool moving{false};

    double elapsed(const std::string& value, double nowMs) {
        if (value != text) {
            text = value;
            since = nowMs;
        }
        return nowMs - since;
    }
};

// Encre des gravures et des icônes, selon la finition
struct Look {
    glm::vec3 ink;
    glm::vec3 keyInk;
    float keyTone;
};

Look lookIn(cdp3d::Finish finish) {
    switch (finish) {
        case cdp3d::Finish::Black:
            return {{0.82f, 0.82f, 0.85f}, {0.86f, 0.86f, 0.89f}, 1.25f};
        case cdp3d::Finish::Mahogany:
            return {{0.93f, 0.84f, 0.68f}, {0.95f, 0.87f, 0.72f}, 1.15f};
        case cdp3d::Finish::Silver:
            return {{0.14f, 0.14f, 0.16f}, {0.14f, 0.14f, 0.16f}, 1.0f};
        case cdp3d::Finish::Champagne:
        default:
            return {{0.27f, 0.20f, 0.10f}, {0.22f, 0.17f, 0.09f}, 1.0f};
    }
}
Look lookOf(cdp3d::Finish finish) {
    Look look = lookIn(finish);
    // Icônes éteintes ou inactives : couleur de commun/finitions.json, la même sur les trois appareils
    const cdp3d::Rgb off = cdp3d::finishStyle(finish).ledOff;
    look.keyInk = {off.r, off.g, off.b};
    return look;
}

} // namespace

struct RadioRenderer::Impl {
    FacadeLayout layout;
    RadioStyle style;
    Look look;
    cdp3d::Painter painter;
    bool ready{false};

    Mesh face, lips, screws, equalizerBars, body;
    float bodyDepth{0};
    std::map<std::string, std::unique_ptr<Label>> labels;
    std::map<std::string, std::unique_ptr<Mesh>> knobSkirts, knobCaps;
    std::map<std::string, cdp3d::KnobMeshes> knobInfo;
    std::map<std::string, cdp3d::Tween> presses;
    std::string draggedKnob;
    float dragDegrees{0};
    double needleLeft{-20}, needleRight{-20};
    double dialAt{0};
    std::map<std::string, bool> held;
    Scroll nameScroll, titleScroll;

    cdp3d::Texture logoTexture;
    std::string logoKey;
    bool logoImage{false};
    int logoWidth{0}, logoHeight{0};
    double logoSince{-1e9};

    std::vector<float> levels;
    double levelsAt{0};
    bool animating{false};
    bool blinking{false};
    cdp::TransportLeds transportLeds;   // voyants Précédent / Lecture / Suivant / Arrêt (§0.1)
    double now{0};

    Impl(FacadeLayout l, RadioStyle s)
        : layout(std::move(l)), style(std::move(s)), look(lookOf(style.finish)) {
        levels.assign(32, 0);
    }

    Label& label(const std::string& id) {
        std::unique_ptr<Label>& slot = labels[id];
        if (!slot) {
            slot = std::make_unique<Label>();
        }
        return *slot;
    }

    // Texte TrueType posé sur la façade ; redessiné quand il change
    void text(const std::string& id, const Rect& r, float z, const std::string& value,
              float size, float spacing, glm::vec3 color, Align align = Align::Center,
              float opacity = 1, const glm::mat4& base = glm::mat4(1)) {
        if (value.empty()) {
            return;
        }
        Label& out = label(id);
        const Rgba ink = rgba(color);
        const std::string key = value + std::to_string(ink.r * 65536 + ink.g * 256 + ink.b);
        if (out.begin(key, r.w, r.h, painter.pixelScale())) {
            cdp3d::TrueTypeFont& font = painter.font();
            float fit = size;
            float width = font.textWidth(value, fit, spacing);
            if (width > r.w) {
                fit = std::max(6.0f, fit * r.w / width);
                width = font.textWidth(value, fit, spacing);
            }
            const float x = align == Align::Left    ? 0
                            : align == Align::Right ? r.w - width
                                                    : (r.w - width) / 2;
            font.draw(out.surface, value, x, r.h / 2, fit, ink, spacing);
            out.commit();
        }
        painter.image(r, z, out.texture, opacity, false, base);
    }

    // Vignette de la station posée dans l'afficheur (façades Android)
    bool logoInLcd() const {
        const Element* logo = layout.first(Kind::Logo);
        const Element* lcd = layout.first(Kind::Lcd);
        return logo && lcd && logo->rect.x >= lcd->rect.x && logo->rect.y >= lcd->rect.y &&
               logo->rect.x + logo->rect.w <= lcd->rect.x + lcd->rect.w &&
               logo->rect.y + logo->rect.h <= lcd->rect.y + lcd->rect.h;
    }

    // ---------------------------------------------------------- création
    bool create(cdp3d::Quality quality, std::string& error) {
        const cdp3d::FormatScope formatScope(layout.format);
        const int segments = cdp3d::qualitySettings(quality).cornerSegments;
        std::vector<cdp3d::Opening> openings;
        for (const Element& e : layout.elements) {
            float depth = 0;
            if (e.kind == Kind::Lcd) {
                depth = radioStyle().lcdDepth;
            } else if (e.kind == Kind::Logo) {
                if (logoInLcd()) {
                    continue;   // vignette posée dans l'afficheur (Android) : pas d'ouverture
                }
                depth = radioStyle().logoDepth;
            } else if (e.kind == Kind::VuMeter) {
                depth = radioStyle().vuDepth;
            } else {
                continue;
            }
            const Rect r = e.rect;
            openings.push_back({{r.cx(), layout.format.height - r.cy()}, r.w, r.h, 6, depth, 0});
        }
        cdp3d::PainterStyle painted;
        painted.finish = style.finish;
        painted.textureDir = style.textureDir;
        const int occlusionSize = cdp3d::qualitySettings(quality).occlusionSize;
        const cdp3d::ImageData atlas = cdp3d::loadIconAtlas(
            "tuner", cdp3d::kRadioIconColumns, cdp3d::kRadioIconRows, error);
        if (atlas.width == 0) {
            return false;
        }
        if (!painter.create(quality, painted, atlas, cdp3d::kRadioIconColumns, cdp3d::kRadioIconRows,
                            cdp3d::facadeOcclusion(occlusionSize, occlusionSize / 2, openings),
                            "", error)) {
            return false;
        }
        const cdp3d::PlateMeshes plate =
            cdp3d::piercedPlate(openings, radioStyle().corner, 3, radioStyle().thickness, 5, segments, layout.format);
        face.upload(plate.face);
        lips.upload(plate.lips);
        cdp3d::MeshData heads;
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Screw) {
                heads.append(cdp3d::screwHead({e.rect.cx(), layout.format.height - e.rect.cy()},
                                              e.radius));
            }
        }
        if (!heads.indices.empty()) {
            screws.upload(heads);
        }
        const Element* lcd = layout.first(Kind::Lcd);
        if (layout.lcd.analyzer.w > 0) {
            const Rect a = layout.lcd.analyzer;
            equalizerBars.upload(cdp3d::equalizerMesh(
                {lcd->rect.x + a.x, lcd->rect.y + a.y, a.w, a.h}, layout.lcd.columns,
                layout.lcd.rows, layout.format));
        }
        for (const Element& e : layout.elements) {
            if (e.kind != Kind::Knob) {
                continue;
            }
            const int teeth = cdp3d::qualitySettings(quality).teeth;
            const cdp3d::KnobMeshes knob =
                cdp3d::knobMeshes(e.radius, e.height, e.radius < 40 ? teeth / 2 : teeth,
                                  segments);
            knobSkirts[e.id] = std::make_unique<Mesh>();
            knobSkirts[e.id]->upload(knob.skirt);
            knobCaps[e.id] = std::make_unique<Mesh>();
            knobCaps[e.id]->upload(knob.cap);
            knobInfo[e.id] = knob;
        }
        ready = true;
        return true;
    }

    void destroy() {
        face.destroy();
        lips.destroy();
        screws.destroy();
        equalizerBars.destroy();
        body.destroy();
        bodyDepth = 0;
        labels.clear();
        knobSkirts.clear();
        knobCaps.clear();
        logoTexture.destroy();
        logoKey.clear();
        painter.destroy();
        ready = false;
    }

    float press(const std::string& command, const RadioView& view) {
        const bool down = view.button(command).pressed;
        cdp3d::Tween& tween = presses[command];
        bool& was = held[command];
        if (down != was) {
            was = down;
            if (down) {
                transportLeds.press(command, now);   // flash bref des touches Précédent, Suivant, Arrêt
            }
            tween.to(down ? 1.0f : 0.0f, now, down ? 70.0f : 160.0f,
                     down ? cdp3d::Curve::CubicOut : cdp3d::Curve::Spring, down ? 0 : 0.08f);
        }
        animating = animating || tween.active(now);
        return tween.value(now);
    }

    // ---------------------------------------------------------- façade
    void drawPlate() {
        painter.metal(face, glm::mat4(1), painter.surfaceColor(0.93f), true, 0.35f, 0.6f, 0.9f,
                      1.0f);
        painter.metal(lips, glm::mat4(1), painter.surfaceColor(1.06f), true, 0.2f, 0.3f, 0, 0.8f);
        if (screws.vertexCount() > 0) {
            painter.metal(screws, glm::mat4(1), painter.surfaceColor(0.72f), true, 0.2f, 0.2f, 0,
                          0.3f);
        }
        for (const Element& e : layout.elements) {
            if (e.kind != Kind::Plate) {
                continue;
            }
            painter.shadow(e.rect.inset(-9), 0.15f, 0.34f);
            painter.metal(painter.plate(e.rect.w, e.rect.h, 8, 4, radioStyle().plaqueHeight, -1),
                          glm::translate(glm::mat4(1),
                                         worldPoint({e.rect.cx(), e.rect.cy()}, 0)),
                          painter.surfaceColor(0.97f), true, 0.35f, 0.6f, 0, 0.9f);
        }
    }

    float layerZ(const Element& e) const { return e.layer > 0 ? radioStyle().plaqueHeight + 0.4f : 0.3f; }

    void drawMarkings(const RadioView& view) {
        for (const Element& e : layout.elements) {
            const float z = layerZ(e);
            if (e.kind == Kind::Engraving) {
                text(e.id, e.rect, z, e.text, e.size, e.spacing, look.ink, e.align, 0.92f);
            } else if (e.kind == Kind::Network) {
                drawNetwork(e, view, z);
            } else if (e.kind == Kind::StreamFlags) {
                const bool lit[2] = {view.power && view.stereo, view.power && view.hd};
                const std::string words[2] = {cdpack::text("tuner.afficheur.stereo"), cdpack::text("tuner.afficheur.hd")};
                const float split = e.rect.w * 0.62f;
                const Rect parts[2] = {{e.rect.x, e.rect.y, split - 12, e.rect.h},
                                       {e.rect.x + split + 12, e.rect.y, e.rect.w - split - 12,
                                        e.rect.h}};
                for (int i = 0; i < 2; ++i) {
                    text(e.id + std::to_string(i), parts[i], z, words[i], e.size, e.spacing,
                         lit[i] ? litInk() : look.ink, i == 0 ? Align::Right : Align::Left,
                         lit[i] ? 1.0f : 0.45f);
                }
                text(e.id + "-sep", {e.rect.x + split - 12, e.rect.y, 24, e.rect.h}, z,
                     "\xC2\xB7", e.size, 0, look.ink, Align::Center, 0.7f);
            } else if (e.kind == Kind::VolumeValue) {
                if (view.power && e.value == "nu") {
                    // Android : le niveau seul, en encre de la façade
                    text(e.id, e.rect, z, view.muted ? std::string("--") : std::to_string(view.volume),
                         e.size, e.spacing, look.ink, e.align);
                } else if (view.power) {
                    text(e.id, e.rect, z,
                         (view.muted ? "-- " : "\xE2\x80\x94 ") + std::to_string(view.volume),
                         e.size, e.spacing, e.hasColor ? vec(e.color) : vec(layout.accent),
                         Align::Left);
                }
            }
        }
    }

    // Légende rétroéclairée : lisible sur toutes les finitions
    glm::vec3 litInk() const {
        const glm::vec3 accent = vec(layout.lcdColor);
        return style.finish == cdp3d::Finish::Black ? glm::mix(accent, glm::vec3(1), 0.35f)
                                                    : accent * 0.72f;
    }

    void drawNetwork(const Element& e, const RadioView& view, float z) {
        const int bars = view.power ? view.networkBars : 0;
        Label& icon = label(e.id + "-icone");
        const Rect area{e.rect.x, e.rect.y, 30, e.rect.h};
        if (icon.begin(std::to_string(bars), area.w, area.h, painter.pixelScale())) {
            drawWifi(icon.surface, area.w / 2, area.h - 3, 17, bars, rgba(litInk()),
                     rgba(look.ink, 0.28f));
            icon.commit();
        }
        painter.image(area, z, icon.texture);
        text(e.id, {e.rect.x + 36, e.rect.y, e.rect.w - 36, e.rect.h}, z,
             networkLegend(view, bars), e.size, e.spacing, look.ink, Align::Left, 0.92f);
    }

    // ---------------------------------------------------------- afficheur
    // Ligne à matrice de points. `scroll` : défile si le texte dépasse
    void line(const std::string& id, const Rect& window, float centerY, float pitch,
              float left, float width, const std::string& value, glm::vec3 color, float z,
              Align align, Scroll* scroll, float opacity = 1) {
        if (value.empty() || width <= 0) {
            return;
        }
        const std::string ascii = lcdText(value);
        const float full = cdp3d::lcd::matrixWidth(ascii, pitch);
        float offset = 0;
        if (scroll) {
            offset = scrollOffset(full - width, scroll->elapsed(ascii, now));
            scroll->moving = full > width;
        }
        const Rect area{window.x + left, window.y + centerY - 3.5f * pitch - 1, width,
                        7 * pitch + 2};
        Label& out = label(id);
        const std::string key = ascii + '|' + std::to_string(static_cast<int>(offset * 4)) +
                                '|' + std::to_string(static_cast<int>(align));
        if (out.begin(key, area.w, area.h, painter.pixelScale())) {
            float x = 0;
            if (full <= width) {
                x = align == Align::Right    ? width - full
                    : align == Align::Center ? (width - full) / 2
                                             : 0;
            }
            cdp3d::lcd::drawMatrix(out.surface, ascii, x - offset, 1, pitch, rgba(color));
            out.commit();
        }
        painter.image(area, z, out.texture, opacity, true);
    }

    void drawLcd(const RadioView& view) {
        const Element& e = *layout.first(Kind::Lcd);
        const Rect window = e.rect;
        const LcdLayout& lcd = layout.lcd;
        const glm::vec3 colour = vec(layout.lcdColor);
        const glm::vec3 background = colour * 0.028f + cdp3d::color3("fond_afficheur");
        const float floor = -radioStyle().lcdDepth;
        painter.solid(window.inset(-1), floor,
                      glm::vec4(view.power ? background : glm::vec3(0.012f), 1));
        const float z = floor + 0.6f;
        const float inner = window.w - 2 * lcd.margin;
        if (view.power) {
            const LcdContent content = lcdContent(view, layout);
            if (!content.message.empty()) {
                line("lcd-etat", window, lcd.state, lcd.stateDot, lcd.margin, inner,
                     content.message, colour, z, Align::Left, nullptr);
            } else {
                // Le format garde au moins 40 % de la ligne, davantage si son texte est plus long
                const float formatWidth =
                    std::clamp(cdp3d::lcd::matrixWidth(lcdText(content.stateRight), lcd.stateDot) + 4,
                               inner * 0.4f, inner * 0.6f);
                line("lcd-etat", window, lcd.state, lcd.stateDot, lcd.margin, inner - formatWidth,
                     content.stateLeft, colour, z, Align::Left, nullptr, 0.85f);
                line("lcd-format", window, lcd.state, lcd.stateDot, lcd.margin + inner - formatWidth,
                     formatWidth, content.stateRight, colour, z, Align::Right, nullptr, 0.85f);
                line("lcd-position", window, lcd.state, lcd.stateDot, window.w / 2 - 90, 180,
                     content.stateCenter, colour, z, Align::Center, nullptr, 0.7f);
            }
            const float textLeft = lcd.textLeft > 0 ? lcd.textLeft : lcd.margin;
            const float textWidth = window.w - textLeft - lcd.margin;
            line("lcd-nom", window, lcd.name, lcd.nameDot, textLeft, textWidth, view.station,
                 colour, z, Align::Left, &nameScroll);
            if (lcd.title2 >= 0) {
                // Titre sur deux lignes : la première coupée entre deux mots, la seconde défile si besoin
                const std::string ascii = lcdText(view.title);
                std::string first = ascii;
                std::string second;
                if (cdp3d::lcd::matrixWidth(ascii, lcd.titleDot) > textWidth) {
                    size_t cut = std::string::npos;
                    for (size_t at = ascii.find(' '); at != std::string::npos; at = ascii.find(' ', at + 1)) {
                        if (cdp3d::lcd::matrixWidth(ascii.substr(0, at), lcd.titleDot) > textWidth) {
                            break;
                        }
                        cut = at;
                    }
                    if (cut == std::string::npos) {
                        cut = ascii.size() * textWidth > 0
                                  ? std::min(ascii.size(), static_cast<size_t>(textWidth / (6 * lcd.titleDot)))
                                  : ascii.size();
                    }
                    first = ascii.substr(0, cut);
                    second = ascii.substr(std::min(ascii.size(), cut + (ascii[cut == ascii.size() ? 0 : cut] == ' ' ? 1 : 0)));
                }
                line("lcd-titre", window, lcd.title, lcd.titleDot, textLeft, textWidth, first, colour, z,
                     Align::Left, nullptr, 0.92f);
                line("lcd-titre2", window, lcd.title2, lcd.titleDot, textLeft, textWidth, second, colour,
                     z, Align::Left, &titleScroll, 0.92f);
            } else {
                line("lcd-titre", window, lcd.title, lcd.titleDot, textLeft, textWidth, view.title,
                     colour, z, Align::Left, &titleScroll, 0.92f);
            }
            if (lcd.buffer >= 0 && !view.splash) {
                drawBuffer(view, window, z, colour);
            }
            if (lcd.details >= 0) {
                line("lcd-details", window, lcd.details, lcd.detailsDot, lcd.textLeft > 0 ? lcd.textLeft : lcd.margin,
                     lcd.textLeft > 0 ? window.w - lcd.textLeft - lcd.margin : inner * 0.8f, view.details,
                     colour, z, Align::Left, nullptr, 0.7f);
            }
            if (lcd.signal.w > 0) {
                const int lit = static_cast<int>(std::lround(5 * view.quality));
                const float step = lcd.signal.w / 5;
                for (int i = 0; i < 5; ++i) {
                    const float height = lcd.signal.h * (0.32f + 0.17f * i);
                    painter.solid({window.x + lcd.signal.x + step * i,
                                   window.y + lcd.signal.y + lcd.signal.h - height,
                                   step * 0.62f, height},
                                  z, glm::vec4(colour * (i < lit ? 0.9f : 0.18f), 1));
                }
            }
        }
        if (equalizerBars.vertexCount() > 0 && view.power) {
            painter.equalizer(equalizerBars, glm::translate(glm::mat4(1), {0.0f, 0.0f, z}),
                              levels, lcd.columns, lcd.rows, colour);
        }
    }

    void drawBuffer(const RadioView& view, const Rect& window, float z,
                    const glm::vec3& colour) {
        const LcdLayout& lcd = layout.lcd;
        const float pitch = lcd.stateDot * 0.9f;
        const std::string bufferLabel = cdpack::text("tuner.afficheur.tampon");
        const float labelWidth = cdp3d::lcd::matrixWidth(bufferLabel, pitch);
        const float percentWidth = cdp3d::lcd::matrixWidth("100 %", pitch);
        line("lcd-tampon", window, lcd.buffer, pitch, lcd.margin, labelWidth, bufferLabel, colour,
             z, Align::Left, nullptr, 0.65f);
        const float left = window.x + lcd.margin + labelWidth + 12;
        const float right = window.x + window.w - lcd.margin - percentWidth - 12;
        const Rect track{left, window.y + lcd.buffer - 3, right - left, 6};
        painter.solid(track, z, glm::vec4(colour * 0.16f, 1));
        const float filled = track.w * std::clamp(view.bufferPercent, 0, 100) / 100.0f;
        if (filled >= 1) {
            painter.solid({track.x, track.y, filled, track.h}, z + 0.1f,
                          glm::vec4(colour * 0.82f, 1));
        }
        line("lcd-pourcent", window, lcd.buffer, pitch, window.w - lcd.margin - percentWidth,
             percentWidth, std::to_string(view.bufferPercent) + " %", colour, z, Align::Right,
             nullptr, 0.65f);
    }

    void drawLogo(const RadioView& view) {
        const Element* e = layout.first(Kind::Logo);
        if (!e) {
            return;
        }
        const Rect window = e->rect;
        const bool embedded = logoInLcd();
        const float floor = embedded ? -radioStyle().lcdDepth + 0.7f : -radioStyle().logoDepth;
        if (embedded && !view.power) {
            return;
        }
        painter.solid(window.inset(-1), floor,
                      embedded ? color4(8, 11, 24) : view.power ? color4(26, 22, 18) : color4(8, 8, 8));
        if (!view.power || view.splash || view.stationUuid.empty()) {
            return;
        }
        const std::string key =
            view.stationUuid + '|' + std::to_string(view.logo.size()) + '|' +
            std::to_string(painter.pixelScale());
        if (key != logoKey) {
            const bool changed = logoKey.compare(0, view.stationUuid.size(),
                                                 view.stationUuid) != 0;
            logoKey = key;
            if (changed) {
                logoSince = now;
            }
            logoImage = false;
            if (!view.logo.empty()) {
                const auto* bytes = reinterpret_cast<const stbi_uc*>(view.logo.data());
                const int length = static_cast<int>(view.logo.size());
                int width = 0, height = 0, channels = 0;
                // Taille vérifiée avant le décodage
                if (stbi_info_from_memory(bytes, length, &width, &height, &channels) &&
                    width > 0 && height > 0 && width <= 1024 && height <= 1024) {
                    stbi_uc* pixels = stbi_load_from_memory(bytes, length, &width, &height,
                                                            &channels, 4);
                    if (pixels) {
                        logoTexture.upload(width, height, pixels, cdp3d::Wrap::Clamp, false);
                        stbi_image_free(pixels);
                        logoImage = true;
                        logoWidth = width;
                        logoHeight = height;
                    }
                }
            }
        }
        const float fade = static_cast<float>(std::clamp((now - logoSince) / radioStyle().logoFadeMs, 0.0, 1.0));
        animating = animating || fade < 1;
        if (logoImage) {
            const Rect room = window.inset(window.w * 0.09f);
            const float scale = std::min(room.w / logoWidth, room.h / logoHeight);
            const float w = logoWidth * scale;
            const float h = logoHeight * scale;
            painter.image({room.cx() - w / 2, room.cy() - h / 2, w, h}, floor + 0.8f,
                          logoTexture, fade);
        } else {
            Label& out = label("logo-genere");
            if (out.begin(view.stationUuid + view.station + view.stationTags, window.w, window.h,
                          painter.pixelScale())) {
                drawGeneratedLogo(out.surface, painter.font(), layout.accent, view.station,
                                  view.stationTags);
                out.commit();
            }
            painter.image(window, floor + 0.8f, out.texture, fade);
        }
    }

    void drawVu(const RadioView& view) {
        animating = animating || std::abs(view.vuLeftDb - needleLeft) > 0.02 ||
                    std::abs(view.vuRightDb - needleRight) > 0.02;
        needleLeft = view.vuLeftDb;
        needleRight = view.vuRightDb;
        for (const Element& e : layout.elements) {
            if (e.kind != Kind::VuMeter) {
                continue;
            }
            const Rect window = e.rect;
            Label& faceLabel = label(e.id);
            if (faceLabel.begin(view.power ? "allume" : "eteint", window.w, window.h,
                                painter.pixelScale())) {
                drawVuFace(faceLabel.surface, painter.font(), view.power);
                faceLabel.commit();
            }
            const float floor = -radioStyle().vuDepth;
            painter.image(window.inset(-1), floor + 0.5f, faceLabel.texture);
            const VuGeometry geometry = vuGeometry(window.w, window.h);
            const double db = e.role == "droite" ? view.vuRightDb : view.vuLeftDb;
            const float angle = glm::radians(vuAngle(db));
            const glm::vec3 pivot = worldPoint(
                {window.x + geometry.pivotX, window.y + geometry.pivotY}, floor + 2.2f);
            // Visible seulement dans la fenêtre : la base est sous le bord inférieur
            const float hidden = geometry.pivotY - window.h + 2;
            const float from = hidden / std::cos(angle);
            const float span = geometry.needle - from;
            const auto needle = [&](glm::vec3 shift, float width, glm::vec4 tint,
                                    float opacity) {
                glm::mat4 m = glm::translate(glm::mat4(1), pivot + shift);
                m = glm::rotate(m, -angle, {0.0f, 0.0f, 1.0f});
                m = glm::translate(m, {0.0f, from + span / 2, 0.0f});
                painter.quadMesh(glm::scale(m, {width, span, 1.0f}), tint, opacity);
            };
            needle({4.0f, -4.0f, -1.2f}, 2.6f, color4(0, 0, 0), 0.22f);
            needle({0.0f, 0.0f, 0.0f}, 2.0f, color4(20, 16, 12), 1);
            // Calotte du pivot
            const Rect cap{window.x + geometry.pivotX - 13, window.y + window.h - 11, 26, 11};
            painter.metal(painter.plate(cap.w, cap.h, 5, 2, 1.5f, -1),
                          glm::translate(glm::mat4(1),
                                         worldPoint({cap.cx(), cap.cy()}, floor + 2.6f)),
                          glm::vec3(0.07f), false, 0.4f, 0.1f, 0, 0);
        }
    }

    void drawDial(const RadioView& view) {
        const Element* e = layout.first(Kind::Dial);
        if (!e) {
            return;
        }
        const Rect area = e->rect;
        animating = animating || std::abs(view.dialPosition - dialAt) > 1e-4;
        dialAt = view.dialPosition;
        Label& band = label(e->id);
        std::string key = std::to_string(view.bandSize) + '|' + view.genre +
                          (view.power ? "+" : "-");
        for (const webradio::Zone& zone : view.zones) {
            key += zone.genre + std::to_string(zone.first);
        }
        if (band.begin(key, area.w, area.h, painter.pixelScale())) {
            drawDialBand(band.surface, painter.font(), layout.dial, view.bandSize, view.zones,
                         view.power ? view.genre : std::string(), view.power);
            band.commit();
        }
        const float z = -radioStyle().lcdDepth + 1.0f;
        painter.image(area, z, band.texture);
        // Aiguille : tige rouge devant la graduation, avec son ombre
        const float x = area.x + 8 + (area.w - 16) * static_cast<float>(view.dialPosition);
        const float top = area.y + layout.dial.needleTop;
        const float height = layout.dial.needleBottom - layout.dial.needleTop;
        painter.solid({x + 3, top + 3, 2.5f, height}, z + 0.2f, color4(0, 0, 0), 0.4f);
        if (view.power && cdp3d::qualitySettings(painter.quality()).halo) {
            painter.solid({x - 4, top, 8, height}, z + 1.0f, color4(255, 60, 44), 0.14f);
        }
        painter.metal(painter.plate(3.4f, height, 1.5f, 1.2f, 1.5f, 0),
                      glm::translate(glm::mat4(1),
                                     worldPoint({x, top + height / 2}, z + 1.2f)),
                      cdp3d::color3(view.power ? "voyant_marche" : "voyant_veille"),
                      false, 0.25f, 0.05f, 0, 0);
    }

    void drawLamps(const RadioView& view) {
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Led) {
                const bool lit = view.power && (e.role == "wifi"    ? view.wifiLed
                                                : e.role == "flux"  ? view.streamLed
                                                : e.role == "enreg" ? view.recordLed
                                                                    : false);
                painter.led(e.center(), 0.5f, e.radius, vec(e.color), lit ? 1.0f : 0.0f);
                text(e.id, {e.rect.x + 2 * e.radius + 5, e.rect.cy() - 9, 70, 18}, 0.3f, e.text,
                     11.5f, 2.2f, look.ink, Align::Left, 0.9f);
            } else if (e.kind == Kind::LedBar) {
                const int count = e.segments;
                const float gap = 2;
                const float width = (e.rect.w - gap * (count - 1)) / count;
                const int lit =
                    view.power ? static_cast<int>(std::lround(count * view.quality)) : 0;
                for (int i = 0; i < count; ++i) {
                    const glm::vec3 tint = i >= count - 1   ? cdp3d::color3("vu_rouge")
                                           : i >= count - 3 ? cdp3d::color3("vu_orange")
                                                            : cdp3d::color3("vu_vert");
                    const Rect r{e.rect.x + i * (width + gap), e.rect.y, width, e.rect.h};
                    painter.solid(r.inset(-1), 0.3f, color4(20, 20, 22), 0.45f);
                    painter.solid(r, 0.6f,
                                  glm::vec4(i < lit ? tint : cdp3d::color3("vu_eteint"), 1));
                }
            }
        }
    }

    // ---------------------------------------------------------- commandes
    // État réel du flux pour les voyants de transport ; Connexion et mise en tampon : le son n'a
    // pas encore démarré
    static cdp::TransportState transportOf(const RadioView& view) {
        switch (view.state) {
            case webradio::StreamState::Live: return cdp::TransportState::Playing;
            case webradio::StreamState::Paused: return cdp::TransportState::Paused;
            case webradio::StreamState::Connecting:
            case webradio::StreamState::Buffering: return cdp::TransportState::Connecting;
            default: return cdp::TransportState::Stopped;
        }
    }

    glm::vec3 keyTint() const { return painter.finishTint(0.95f * look.keyTone); }

    void drawKey(const Element& e, const RadioView& view) {
        const bool memory = e.kind == Kind::PresetKey;
        const float amount = press(e.command, view);
        const float height = memory ? radioStyle().memoryHeight : radioStyle().keyHeight;
        const float travel = memory ? radioStyle().travel * 0.6f : radioStyle().travel;
        const float sink = std::clamp(amount, -0.2f, 1.0f) * travel;
        if (e.round()) {
            // Petit bouton rond (comme sur le lecteur de CD) : ombre ronde, la tache rectangulaire serait visible
            painter.halo(e.center(), 0.15f, e.radius + 8.0f, glm::vec3(0),
                         0.5f - 0.15f * std::clamp(amount, 0.0f, 1.0f));
        } else {
            painter.shadow(e.rect.inset(-9).inset(4 * std::max(amount, 0.0f)), 0.12f,
                           0.40f - 0.12f * std::clamp(amount, 0.0f, 1.0f));
        }

        const bool caption = !e.text.empty();
        const bool valued = e.value == "pays";
        const bool wide = e.rect.w > e.rect.h * 1.6f && e.rect.h < 52;
        KeyPaint paint;
        paint.size = {e.rect.w, e.rect.h};
        paint.icon = e.icon.empty() ? -1 : cdp3d::radioIconIndex(e.icon);
        paint.iconCenter = {0.5f, 0.5f};
        paint.iconSize = std::min(e.rect.h * 0.62f, e.rect.w * 0.62f);
        if (paint.icon >= 0 && (valued || (caption && wide))) {
            paint.iconCenter = {0.34f, 0.5f};
            paint.iconSize = std::min(e.rect.h * 0.70f, e.rect.w * 0.40f);
        } else if (paint.icon >= 0 && caption) {
            paint.iconCenter = {0.5f, 0.40f};
            paint.iconSize = std::min(e.rect.h * 0.52f, e.rect.w * 0.52f);
        }
        paint.press = std::clamp(amount, 0.0f, 1.0f);
        paint.color = keyTint();
        paint.concentric = !memory;
        paint.sheen = memory ? 0.2f : 0.45f;

        // Rétroéclairage des icônes
        const bool coloured = e.hasColor;
        const bool isPower = e.command == "power";
        const bool muting = e.command == "mute" && view.muted && view.power;
        const bool backlit = coloured && view.power;
        paint.ledOn = coloured ? vec(e.color) : litInk();
        paint.ledOff = look.keyInk;
        paint.led = muting ? 1.0f : backlit ? 1.0f : 0.0f;
        const bool transport = cdp::isTransportCommand(e.command);
        const bool source = e.command == "cd" || e.command == "usb" || e.command == "radio";
        if (transport) {
            // Voyant piloté par l'état réel du flux, pas par le clic ni la mise sous tension (§0.1) ;
            // pendant la connexion, Lecture/Pause reste éteint jusqu'au premier son
            bool animated = false;
            paint.led = transportLeds.level(e.command, transportOf(view), view.power, now, &animated);
            blinking = blinking || animated;
            paint.ledOn = litInk();
        } else if (source) {
            // Sélecteur de source : seul l'appareil affiché (le tuner) est allumé (§0.3)
            paint.led = e.command == "radio" && view.power ? 1.0f : 0.0f;
            paint.ledOn = litInk();
        }
        if (isPower && !view.power) {
            // En veille, seul ce voyant reste faiblement allumé
            paint.ledOff = glm::mix(look.keyInk, paint.ledOn, 0.35f);
        }
        const float topZ = height - sink;
        const cdp3d::Rect r = e.rect;
        if (e.round()) {
            // Petit bouton rond (Bluetooth) : anneau lumineux autour, recouvert au centre
            painter.halo(e.center(), 0.2f, e.radius * 1.68f, litInk(),
                         0.35f + 0.65f * (e.command == "bluetooth" && view.bluetooth && view.power ? 1.0f : 0.0f));
        }
        painter.key(painter.plate(r.w, r.h, e.round() ? e.radius : (memory ? 5.0f : 9.0f),
                                  memory ? 1.5f : 2.5f, height, -3),
                    glm::translate(glm::mat4(1), worldPoint({r.cx(), r.cy()}, -sink)), paint);

        // Libellé : plein et lumineux quand la touche est active, atténué au repos (§0.2)
        const bool labelOn = (transport || source) ? paint.led > 0.5f : (backlit || muting);
        const float labelOpacity = cdp::labelAlpha(labelOn || isPower || (view.power && !transport && !source));
        const glm::vec3 ink = (labelOn && !isPower) ? litInk() : look.keyInk;
        const float textZ = topZ + 0.4f;
        if (valued) {
            text(e.id + "-valeur", {r.x + r.w * 0.52f, r.y, r.w * 0.40f, r.h}, textZ,
                 view.country, 15, 1.5f, ink, Align::Left, labelOpacity);
        }
        if (e.dot && caption) {
            // Pastille et texte (Android) : allumés quand la fonction est en cours
            const bool lit = view.power && (e.command == "radio" ||
                                            (e.command == "search" && view.search.visible) ||
                                            (e.command == "country" && view.countries.visible) ||
                                            (e.command == "genre" && view.countries.visible && view.countries.genreMode));
            painter.led({r.x + 12, r.cy()}, textZ - 0.2f, 3.0f, litInk() * 1.2f, lit ? 1.0f : 0.0f);
            text(e.id + "-texte", {r.x + 20, r.y, r.w - 24, r.h}, textZ, e.text, e.size, 1.4f,
                 lit ? litInk() : look.keyInk, Align::Center, cdp::labelAlpha(lit));
        } else if (!memory && caption) {
            if (paint.icon >= 0 && wide) {
                text(e.id + "-texte", {r.x + r.w * 0.50f, r.y, r.w * 0.44f, r.h}, textZ, e.text,
                     12.5f, 2, ink, Align::Left, labelOpacity);
            } else if (paint.icon < 0) {
                text(e.id + "-texte", r, textZ, e.text, 13, 1.5f, ink, Align::Center, labelOpacity);
            } else {
                text(e.id + "-texte", {r.x + 2, r.y + r.h * 0.68f, r.w - 4, r.h * 0.22f}, textZ,
                     e.text, 10.5f, 2.2f, ink, Align::Center, labelOpacity);
            }
        }
        if (memory) {
            drawMemory(e, view, textZ, ink, paint.press);
        }
    }

    // Contenu d'une touche mémoire : chiffre, voyant et légende ; ou touche CD
    void drawMemory(const Element& e, const RadioView& view, float z, glm::vec3 ink,
                    float pressed) {
        const Rect r = e.rect;
        if (e.command.rfind("preset", 0) != 0) {
            text(e.id + "-texte", {r.x, r.y + r.h * 0.66f, r.w, r.h * 0.26f}, z, e.text, 12, 2,
                 ink);
            return;
        }
        const int index = e.command.back() - '1';
        const webradio::PresetView& preset = view.presets[index];
        const std::string number(1, e.command.back());
        if (e.led == LedPlace::Tile) {
            drawTilePreset(e, view, preset, number, z, ink, pressed);
            return;
        }
        if (e.rect.w < e.rect.h * 1.2f) {
            drawSquarePreset(e, view, preset, number, z, ink);
            return;
        }
        const glm::vec3 accent = vec(layout.accent);
        const glm::vec3 lamp = e.led == LedPlace::Left ? vec(layout.lcdColor) : accent;
        const float lit = preset.active ? 1.0f : 0.0f;
        if (e.led == LedPlace::Left) {
            painter.led({r.x + r.w * 0.34f, r.cy()}, z - 0.2f, 3.2f, lamp, lit);
            text(e.id + "-n", {r.x + r.w * 0.42f, r.y, r.w * 0.24f, r.h}, z, number, 15, 0, ink);
        } else if (e.led == LedPlace::Top) {
            painter.led({r.cx() - 11, r.y + r.h * 0.36f}, z - 0.2f, 3.0f, lamp, lit);
            text(e.id + "-n", {r.cx() - 5, r.y + r.h * 0.14f, 20, r.h * 0.44f}, z, number, 16, 0,
                 ink);
        } else {
            text(e.id + "-n", {r.x, r.y, r.w, r.h}, z, number, 15, 0, ink);
        }
        if (e.legend && view.power) {
            text(e.id + "-genre", {r.x + 4, r.y + r.h * 0.62f, r.w - 8, r.h * 0.30f}, z,
                 presetLegend(preset.genre), 10.5f, 2, ink, Align::Center, 0.85f);
        }
        if (e.led == LedPlace::Bar) {
            const Rect bar{r.x + r.w * 0.16f, r.y + r.h - 3.5f, r.w * 0.68f, 3};
            painter.solid(bar, z, glm::vec4(preset.active ? lamp : look.ink * 0.5f, 1),
                          preset.active ? 1.0f : 0.25f);
            if (preset.active && cdp3d::qualitySettings(painter.quality()).halo) {
                painter.solid(bar.inset(-2.5f), z + 0.05f, glm::vec4(lamp, 1), 0.22f);
            }
        }
        // Progression de l'appui long, le long du bord inférieur
        if (preset.longPress > 0) {
            painter.solid({r.x + 4, r.y + r.h + 1.5f - radioStyle().travel * 0.2f * pressed,
                           (r.w - 8) * static_cast<float>(preset.longPress), 3.5f},
                          z + 0.2f, glm::vec4(accent, 1));
        }
    }

    // Début d'un nom, avec des points de suspension s'il est plus long (points de code UTF-8)
    static std::string shortened(const std::string& name, size_t limit) {
        size_t count = 0;
        for (size_t i = 0; i < name.size(); ++i) {
            if ((static_cast<unsigned char>(name[i]) & 0xC0) != 0x80) {
                if (++count > limit) {
                    return name.substr(0, i) + "\xE2\x80\xA6";
                }
            }
        }
        return name;
    }

    // Tuile mémoire (Android) : numéro en haut à gauche, vignette de la station, son nom dessous ;
    // une mémoire vide montre un cadre en pointillés avec « + » et « Libre »
    void drawTilePreset(const Element& e, const RadioView& view, const webradio::PresetView& preset,
                        const std::string& number, float z, glm::vec3 ink, float pressed) {
        const Rect r = e.rect;
        const float badgeSize = std::min(r.w * 0.6f, r.h * 0.52f);
        const Rect badge{r.cx() - badgeSize / 2, r.y + r.h * 0.12f, badgeSize, badgeSize};
        text(e.id + "-n", {r.x + 7, r.y + 4, 18, 18}, z, number, 12.5f, 0, ink, Align::Left, 0.8f);
        const bool filled = view.power && preset.filled;
        if (filled) {
            painter.solid(badge.inset(-1.2f), z - 0.1f, color4(20, 20, 22));
            drawPresetLogo(e.command.back() - '1', preset, badge, z);
            text(e.id + "-nom", {r.x + 3, r.y + r.h * 0.62f, r.w - 6, r.h * 0.24f}, z,
                 shortened(preset.name, 9), 11.5f, 0.4f, preset.active ? litInk() : ink, Align::Center);
        } else {
            // Cadre en pointillés et « + », dessinés dans une seule image
            const Rgba dashColor = rgba(look.ink * 0.55f, 0.8f);
            Label& frame = label("vide-" + e.id);
            if (frame.begin("vide|" + std::to_string(rgba(look.ink).b), badge.w, badge.h, painter.pixelScale())) {
                const float dash = 4.0f;
                const float gap = 3.0f;
                for (float x = 0; x < badge.w; x += dash + gap) {
                    const float length = std::min(dash, badge.w - x);
                    frame.surface.fillRect(x, 0, length, 1.3f, dashColor);
                    frame.surface.fillRect(x, badge.h - 1.3f, length, 1.3f, dashColor);
                }
                for (float y = 0; y < badge.h; y += dash + gap) {
                    const float length = std::min(dash, badge.h - y);
                    frame.surface.fillRect(0, y, 1.3f, length, dashColor);
                    frame.surface.fillRect(badge.w - 1.3f, y, 1.3f, length, dashColor);
                }
                const float arm = badge.w * 0.17f;
                frame.surface.fillRect(badge.w / 2 - arm, badge.h / 2 - 0.8f, 2 * arm, 1.6f, dashColor);
                frame.surface.fillRect(badge.w / 2 - 0.8f, badge.h / 2 - arm, 1.6f, 2 * arm, dashColor);
                frame.commit();
            }
            painter.image(badge, z, frame.texture, 1);
            text(e.id + "-nom", {r.x + 3, r.y + r.h * 0.62f, r.w - 6, r.h * 0.24f}, z,
                 cdpack::text("tuner.gravure.libre"), 11.5f, 0.4f, ink, Align::Center, 0.85f);
        }
        if (preset.longPress > 0) {
            painter.solid({r.x + 4, r.y + r.h + 1.5f - radioStyle().travel * 0.2f * pressed,
                           (r.w - 8) * static_cast<float>(preset.longPress), 3.5f},
                          z + 0.2f, glm::vec4(vec(layout.accent), 1));
        }
    }

    // Miniatures des mémoires : logo décodé de chaque station mémorisée
    cdp3d::Texture miniTexture[8];
    std::string miniKey[8];
    bool miniImage[8]{};
    glm::vec2 miniSize[8]{};

    // Logo d'une station mémorisée dans `display` : image décodée une fois, ou logo généré
    void drawPresetLogo(int slot, const webradio::PresetView& preset, const Rect& display, float z) {
            // Logo réel de la station mémorisée, décodé une fois ; à défaut, logo généré
            const std::string key = preset.uuid + '|' +
                                    std::to_string(preset.logo ? preset.logo->size() : size_t(0));
            if (miniKey[slot] != key) {
                miniKey[slot] = key;
                miniImage[slot] = false;
                if (preset.logo && !preset.logo->empty()) {
                    const auto* bytes = reinterpret_cast<const stbi_uc*>(preset.logo->data());
                    const int length = static_cast<int>(preset.logo->size());
                    int width = 0, height = 0, channels = 0;
                    if (stbi_info_from_memory(bytes, length, &width, &height, &channels) &&
                        width > 0 && height > 0 && width <= 1024 && height <= 1024) {
                        stbi_uc* pixels =
                            stbi_load_from_memory(bytes, length, &width, &height, &channels, 4);
                        if (pixels) {
                            miniTexture[slot].upload(width, height, pixels, cdp3d::Wrap::Clamp, false);
                            stbi_image_free(pixels);
                            miniImage[slot] = true;
                            miniSize[slot] = {static_cast<float>(width), static_cast<float>(height)};
                        }
                    }
                }
            }
            if (miniImage[slot]) {
                const Rect room = display.inset(display.w * 0.04f);
                const float scale = std::min(room.w / miniSize[slot].x, room.h / miniSize[slot].y);
                const float w = miniSize[slot].x * scale;
                const float h = miniSize[slot].y * scale;
                painter.image({room.cx() - w / 2, room.cy() - h / 2, w, h}, z + 0.1f,
                              miniTexture[slot]);
            } else {
                Label& out = label("mini-" + std::to_string(slot));
                if (out.begin(preset.name + '|' + preset.genre, display.w, display.h,
                              painter.pixelScale())) {
                    drawGeneratedLogo(out.surface, painter.font(), layout.accent, preset.name,
                                      preset.genre);
                    out.commit();
                }
                painter.image(display, z + 0.1f, out.texture);
            }
    }

    // Touche mémoire carrée : un petit afficheur carré montre le logo de la station mémorisée,
    // noir si la mémoire est vide ; le chiffre dessous, le voyant au bord inférieur
    void drawSquarePreset(const Element& e, const RadioView& view, const webradio::PresetView& preset,
                          const std::string& number, float z, glm::vec3 ink) {
        const Rect r = e.rect;
        const Rect display{r.x + r.w * 0.14f, r.y + r.h * 0.10f, r.w * 0.72f, r.w * 0.72f};
        painter.solid(display.inset(-1.2f), z - 0.1f, color4(20, 20, 22));
        painter.solid(display, z, view.power ? color4(6, 6, 8) : color4(2, 2, 2));
        if (view.power && preset.filled) {
            drawPresetLogo(e.command.back() - '1', preset, display, z);
        }
        text(e.id + "-n", {r.x, r.y + r.h * 0.82f - 6, r.w, r.h * 0.16f}, z, number, 13, 0, ink);
        const glm::vec3 lamp = vec(layout.accent);
        const Rect bar{r.x + r.w * 0.20f, r.y + r.h - 5.0f, r.w * 0.60f, 3};
        painter.solid(bar, z, glm::vec4(preset.active ? lamp : look.ink * 0.5f, 1),
                      preset.active ? 1.0f : 0.25f);
        if (preset.active && cdp3d::qualitySettings(painter.quality()).halo) {
            painter.solid(bar.inset(-2.5f), z + 0.05f, glm::vec4(lamp, 1), 0.22f);
        }
    }

    void drawRoundButton(const Element& e, const RadioView& view) {
        const float amount = press(e.command, view);
        const float sink = std::clamp(amount, -0.2f, 1.0f) * 4;
        const float d = 2 * e.radius;
        painter.shadow(e.rect.inset(-8), 0.12f, 0.40f);
        const glm::mat4 at = glm::translate(glm::mat4(1), worldPoint(e.center(), 0));
        // Bague chromée
        painter.metal(painter.plate(d, d, e.radius, 4, 7, -2), at, painter.surfaceColor(1.12f),
                      true, 0.18f, 0.2f, 0, 0.6f);
        KeyPaint paint;
        const float cap = d * 0.76f;
        paint.size = {cap, cap};
        paint.icon = cdp3d::radioIconIndex(e.icon);
        paint.iconSize = cap * 0.74f;
        paint.color = vec(e.color) * (view.power ? 1.1f : 0.75f);
        paint.ledOff = {0.94f, 0.86f, 0.84f};
        paint.ledOn = {1.0f, 0.96f, 0.92f};
        paint.led = view.power ? 1.0f : 0.0f;
        paint.press = std::clamp(amount, 0.0f, 1.0f);
        paint.roughness = 0.22f;
        paint.sheen = 0;
        painter.key(painter.plate(cap, cap, cap / 2, 4, 12, 2),
                    glm::translate(glm::mat4(1), worldPoint(e.center(), -sink)), paint);
    }

    static float knobAngle(const Element& e, const RadioView& view) {
        // 270° de course pour le volume ; le bouton STATION tourne sans butée
        return e.command == "volume" ? -135.0f + 2.7f * view.volume
                                     : static_cast<float>(view.stationAngle);
    }

    void drawKnob(const Element& e, const RadioView& view) {
        const cdp3d::KnobMeshes& knob = knobInfo[e.id];
        // Le capuchon suit le doigt, avec une légère aimantation vers le cran
        const float degrees =
            knobAngle(e, view) + (draggedKnob == e.id ? dragDegrees * 0.7f : 0.0f);
        // Cuvette autour de la base, puis ombre portée
        painter.shadow(e.rect.inset(-14).inset(-1), 0.10f, 0.50f);
        const glm::mat4 at = glm::translate(glm::mat4(1), worldPoint(e.center(), 0.2f));
        const glm::mat4 turned =
            glm::rotate(at, glm::radians(-degrees), {0.0f, 0.0f, 1.0f});
        painter.metal(*knobSkirts[e.id], turned, painter.surfaceColor(0.78f * look.keyTone),
                      true, 0.28f, 0.3f, 0, 0.2f);
        // Le capuchon est brossé en cercles : les reflets restent fixes
        painter.metal(*knobCaps[e.id], at, painter.finishTint(1.0f * look.keyTone), false,
                      0.24f, 0.8f, 0, 0.35f, true);
        const glm::vec3 tint = vec(e.color);
        const float lit = view.power ? 1.0f : 0.0f;
        const float z = knob.capTop + 0.6f;
        const float radians = glm::radians(degrees);
        const glm::vec2 direction(std::sin(radians), -std::cos(radians));
        if (e.mark == Mark::Dot) {
            const Point p{e.rect.cx() + direction.x * knob.capRadius * 0.72f,
                          e.rect.cy() + direction.y * knob.capRadius * 0.72f};
            painter.led(p, z, std::max(3.5f, e.radius * 0.065f), tint,
                        e.emissive ? lit : 0.8f);
            return;
        }
        const float from = knob.capRadius * 0.45f;
        const float to = knob.capRadius * 0.86f;
        const float width = std::max(2.4f, e.radius * 0.07f);
        glm::mat4 m = glm::rotate(
            glm::translate(glm::mat4(1), worldPoint(e.center(), z)),
            -radians, {0.0f, 0.0f, 1.0f});
        m = glm::translate(m, {0.0f, (from + to) / 2, 0.0f});
        const bool glowing = e.emissive && view.power;
        painter.quadMesh(glm::scale(m, {width, to - from, 1.0f}),
                         glm::vec4(e.emissive && !view.power ? tint * 0.35f : tint, 1));
        if (glowing && cdp3d::qualitySettings(painter.quality()).halo) {
            painter.quadMesh(glm::scale(m, {width * 2.8f, to - from + 4, 1.0f}),
                             glm::vec4(tint, 1), 0.18f);
        }
    }

    void drawControls(const RadioView& view) {
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Key || e.kind == Kind::PresetKey) {
                drawKey(e, view);
            } else if (e.kind == Kind::RoundButton) {
                drawRoundButton(e, view);
            } else if (e.kind == Kind::Knob) {
                drawKnob(e, view);
            } else if (e.kind == Kind::Slider) {
                drawSlider(e, view);
            }
        }
    }

    // Curseur vertical de volume (mêmes cotes et même dessin que celui du lecteur USB)
    void drawSlider(const Element& e, const RadioView& view) {
        // Zone plus large que haute (Android) : curseur horizontal, poignée ronde
        const bool horizontal = e.rect.w > e.rect.h;
        const Rect groove = horizontal ? Rect{e.rect.x + 12, e.rect.cy() - 4.5f, e.rect.w - 24, 9}
                                       : Rect{e.rect.cx() - 3, e.rect.y + 12, 6, e.rect.h - 24};
        painter.shadow(groove.inset(-6), 0.10f, 0.35f);
        painter.solid(groove.inset(-1.5f), 0.25f, color4(12, 12, 15));
        painter.solid(groove, 0.35f, color4(30, 30, 35));
        const float level = static_cast<float>(std::clamp(view.volume, 0, 100)) / 100.0f;
        const float knobY = groove.y + groove.h * (1 - level);
        const float knobX = groove.x + groove.w * level;
        if (view.power) {
            const glm::vec4 fill(vec(layout.lcdColor) * (view.muted ? 0.35f : 0.9f), 1);
            if (horizontal) {
                painter.solid({groove.x + 1, groove.y + 1, knobX - groove.x - 1, groove.h - 2}, 0.45f, fill);
            } else {
                painter.solid({groove.x + 1, knobY, groove.w - 2, groove.y + groove.h - knobY}, 0.45f, fill);
            }
        }
        const float grip = draggedKnob == e.id ? 1.0f : 0.0f;
        const Rect knob = horizontal ? Rect{knobX - 14, groove.cy() - 14, 28, 28}
                                     : Rect{groove.cx() - 20, knobY - 8, 40, 16};
        painter.shadow(knob.inset(-6), 0.12f, 0.45f);
        painter.metal(painter.plate(knob.w, knob.h, horizontal ? 14.0f : 5.0f, 2, 9.0f - 1.5f * grip, -2),
                      glm::translate(glm::mat4(1), worldPoint({knob.cx(), knob.cy()}, 0)),
                      painter.finishTint(0.98f * look.keyTone), false, 0.28f, 0.5f, 0, 0.5f, false);
        if (!horizontal) {
            painter.solid({knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f,
                          glm::vec4(look.ink, 1), 0.8f);
        }
    }

    // ---------------------------------------------------------- popups
    void drawPanel(const Rect& panel) {
        painter.shadow(panel.inset(-26), cdp3d::sceneConstants().popupZ - 14, 0.5f);
        painter.metal(painter.plate(panel.w + 12, panel.h + 12, 14, 4, 0, -12),
                      glm::translate(glm::mat4(1),
                                     worldPoint({panel.cx(), panel.cy()}, cdp3d::sceneConstants().popupZ - 0.4f)),
                      painter.surfaceColor(0.82f), true, 0.3f, 0.4f, 0, 0.4f);
        painter.solid(panel.inset(4), cdp3d::sceneConstants().popupZ,
                      glm::vec4(vec(layout.lcdColor) * 0.03f + glm::vec3(0.02f), 1));
    }

    void drawCountries(const RadioView& view) {
        const webradio::CountryPopupView& popup = view.countries;
        const glm::vec3 colour = vec(layout.lcdColor);
        const PopupLayout& popups = layout.popups;
        drawPanel(popups.countryPanel);
        const float z = cdp3d::sceneConstants().popupZ + 0.6f;
        line("pays-titre", popups.countryTitle, popups.countryTitle.h / 2, 2.4f, 0,
             popups.countryTitle.w,
             popup.title.empty() ? cdpack::text("tuner.fenetre.pays.titre") : popup.title, colour, z, Align::Center, nullptr);
        if (popup.loading || popup.items.empty()) {
            const Rect r = popups.line(popups.lines / 2);
            line("pays-attente", r, r.h / 2, 2.4f, 0, r.w, cdpack::text("tuner.afficheur.chargement"), colour, z,
                 Align::Center, nullptr);
            return;
        }
        const int count = static_cast<int>(popup.items.size());
        const int first = firstCountry(count, popup.selected, popups.lines);
        for (int i = 0; i < popups.lines && first + i < count; ++i) {
            const webradio::CountryItem& item = popup.items[first + i];
            const Rect r = popups.line(i);
            const bool selected = first + i == popup.selected;
            if (selected) {
                painter.solid(r.inset(1), cdp3d::sceneConstants().popupZ + 0.2f, glm::vec4(colour, 1), 0.26f);
            }
            const glm::vec3 tint = selected ? glm::vec3(1) : colour;
            const std::string id = "pays" + std::to_string(i);
            const bool station = !item.code.empty();   // liste des pays ; sinon, enceintes Bluetooth
            line(id, r, r.h / 2, 2.2f, 14, r.w - (station ? 130 : 28),
                 (station ? item.code + "  " : std::string()) + item.name +
                     (item.preferred ? " " + cdpack::text("tuner.fenetre.pays.prefere") : std::string()),
                 tint, z, Align::Left, nullptr);
            if (station) {
                line(id + "-n", r, r.h / 2, 2.0f, r.w - 110, 96,
                     webradio::formatCount(item.stationCount), tint, z, Align::Right, nullptr, 0.8f);
            }
        }
    }

    // Recherche : saisie et station trouvée en haut, clavier tactile dessous
    void drawSearch(const RadioView& view) {
        const webradio::SearchPopupView& search = view.search;
        const glm::vec3 colour = vec(layout.lcdColor);
        const PopupLayout& popups = layout.popups;
        drawPanel(popups.countryPanel);
        const float z = cdp3d::sceneConstants().popupZ + 0.6f;
        const std::string typed = search.text.empty()
                                      ? cdpack::text("tuner.fenetre.recherche.titre")
                                      : search.text + "_";
        line("rech-titre", popups.countryTitle, popups.countryTitle.h / 2, 2.4f, 0,
             popups.countryTitle.w, typed, colour, z, Align::Center, nullptr);
        std::string result;
        if (search.loading) {
            result = cdpack::text("tuner.afficheur.chargement");
        } else if (search.matchCount == 0) {
            result = cdpack::text("tuner.fenetre.recherche.aucun");
        } else {
            result = std::to_string(search.selected + 1) + "/" + std::to_string(search.matchCount) +
                     "  " + search.stationName;
        }
        const Rect info = popups.searchInfo;
        line("rech-info", info, info.h / 2, 2.0f, 8, info.w - 16, result, colour, z, Align::Left,
             nullptr, search.matchCount > 0 ? 1.0f : 0.7f);
        // Tout le clavier dans une seule image : un seul appel de dessin
        const Rect grid = popups.searchGrid;
        Label& keys = label("rech-clavier");
        if (keys.begin("clavier|" + search.pressedKey + "|" + std::to_string(rgba(colour).r * 65536 +
                                                                              rgba(colour).g * 256 +
                                                                              rgba(colour).b),
                       grid.w, grid.h, painter.pixelScale())) {
            cdp3d::TrueTypeFont& font = painter.font();
            for (int key = 0; key < kSearchKeys; ++key) {
                const Rect cell = searchKey(popups, key).inset(2);
                const float x = cell.x - grid.x;
                const float y = cell.y - grid.y;
                const std::string name = searchKeyName(key);
                const bool pressed = search.pressedKey == name;
                const bool enter = name == "entree";
                Rgba back = rgba(colour);
                back.a = static_cast<uint8_t>((pressed ? 0.55f : enter ? 0.32f : 0.14f) * 255);
                keys.surface.fillRect(x, y, cell.w, cell.h, back);
                std::string caption = name;
                if (name == "espace") {
                    caption = cdpack::text("tuner.fenetre.recherche.espace");
                } else if (name == "effacer") {
                    caption = cdpack::text("tuner.fenetre.recherche.effacer");
                } else if (name == "annuler") {
                    caption = cdpack::text("tuner.fenetre.recherche.annuler");
                } else if (enter) {
                    caption = cdpack::text("tuner.fenetre.recherche.entree");
                }
                const float size = name.size() == 1 ? 26.0f : 20.0f;
                const float width = font.textWidth(caption, size, 2);
                font.draw(keys.surface, caption, x + (cell.w - width) / 2, y + cell.h / 2, size,
                          rgba(pressed || enter ? glm::vec3(1) : colour), 2);
            }
            keys.commit();
        }
        painter.image(grid, z, keys.texture);
    }

    void drawDecoder(const RadioView& view) {
        const glm::vec3 colour = vec(layout.lcdColor);
        const PopupLayout& popups = layout.popups;
        const Rect& decoderText = popups.decoderText;
        drawPanel(popups.decoderPanel);
        const float z = cdp3d::sceneConstants().popupZ + 0.6f;
        const std::vector<std::string>& lines = view.decoder.lines;
        Label& message = label("decodeur");
        std::string key;
        for (const std::string& one : lines) {
            key += one + '\n';
        }
        if (message.begin(key, decoderText.w, decoderText.h, painter.pixelScale())) {
            const float step = std::min(34.0f, decoderText.h / std::max<size_t>(1, lines.size()));
            for (size_t i = 0; i < lines.size(); ++i) {
                cdp3d::TrueTypeFont& font = painter.font();
                float size = i == 0 ? 20.0f : 17.0f;
                float width = font.textWidth(lines[i], size);
                if (width > decoderText.w) {
                    size *= decoderText.w / width;
                    width = decoderText.w;
                }
                font.draw(message.surface, lines[i], (decoderText.w - width) / 2,
                          step * (static_cast<float>(i) + 0.5f), size,
                          rgba(i == 0 ? glm::vec3(1) : colour));
            }
            message.commit();
        }
        painter.image(decoderText, z, message.texture);
        painter.solid(popups.decoderOk, cdp3d::sceneConstants().popupZ + 0.3f, glm::vec4(colour, 1), 0.30f);
        text("decodeur-ok", popups.decoderOk, z, cdpack::text("tuner.decodeur.ok"), 24, 3, glm::vec3(1));
    }

    // ---------------------------------------------------------- image
    void updateLevels(const RadioView& view) {
        const double elapsed = std::clamp(now - levelsAt, 0.0, 200.0);
        levelsAt = now;
        for (size_t i = 0; i < levels.size(); ++i) {
            const float target = view.power && i < view.spectrum.size()
                                     ? static_cast<float>(view.spectrum[i])
                                     : 0.0f;
            const float falling =
                levels[i] - radioStyle().equalizerFall * static_cast<float>(elapsed / 1000.0);
            levels[i] = view.power ? std::max(target, falling) : 0.0f;
        }
    }

    void draw(const RadioView& view, const glm::vec3& eye) {
        updateLevels(view);
        const bool popup = view.power && (view.countries.visible || view.decoder.visible || view.search.visible);
        painter.setDim(0);
        if (popup) {
            painter.setDim(0.5f);
        }
        drawPlate();
        drawLcd(view);
        drawDial(view);
        painter.glass(layout.first(Kind::Lcd)->rect, 0.4f, eye);
        drawLogo(view);
        if (const Element* logo = layout.first(Kind::Logo)) {
            painter.glass(logo->rect, 0.4f, eye);
        }
        drawVu(view);
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::VuMeter) {
                painter.glass(e.rect, 0.4f, eye);
            }
        }
        drawMarkings(view);
        drawLamps(view);
        drawControls(view);
        if (popup) {
            painter.setDim(0);
            if (view.search.visible) {
                drawSearch(view);
            } else if (view.countries.visible) {
                drawCountries(view);
            } else {
                drawDecoder(view);
            }
        }
    }
};

RadioRenderer::RadioRenderer(FacadeLayout layout, RadioStyle style)
    : impl_(std::make_unique<Impl>(std::move(layout), std::move(style))) {}
RadioRenderer::~RadioRenderer() = default;

bool RadioRenderer::create(cdp3d::Quality quality, std::string& error) {
    destroy();
    return impl_->create(quality, error);
}

void RadioRenderer::destroy() { impl_->destroy(); }

const FacadeLayout& RadioRenderer::layout() const { return impl_->layout; }

bool RadioRenderer::finishMapped() const { return impl_->painter.mapped(); }

void RadioRenderer::draw(const RadioView& view, const glm::mat4& viewProjection,
                         const glm::vec3& eye, const glm::mat4& rotation, float pixelScale,
                         double nowMs) {
    if (!impl_->ready) {
        return;
    }
    const cdp3d::FormatScope formatScope(impl_->layout.format);
    impl_->now = nowMs;
    impl_->animating = false;
    impl_->blinking = false;
    impl_->painter.begin(viewProjection, eye, rotation, 0, pixelScale);
    impl_->draw(view, eye);
}

void RadioRenderer::render(const RadioView& view, const cdp3d::Camera& camera,
                           const cdp3d::Viewport& viewport, double nowMs) {
    using cdp3d::gl;
    gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const int width = static_cast<int>(std::lround(impl_->layout.format.width * viewport.scale));
    const int height = static_cast<int>(std::lround(impl_->layout.format.height * viewport.scale));
    const int left = static_cast<int>(std::lround(viewport.offsetX));
    const int bottom = viewport.windowHeight - height -
                       static_cast<int>(std::lround(viewport.offsetY));
    gl.Viewport(left, bottom, width, height);
    impl_->painter.stats() = {};
    draw(view, camera.viewProjection(), camera.eye(), glm::mat4(1),
         std::max(0.5f, viewport.scale), nowMs);
}

void RadioRenderer::drawBody(const glm::mat4& viewProjection, const glm::vec3& eye,
                             const glm::mat4& rotation, float depth, Rgb color,
                             float roughness) {
    if (!impl_->ready) {
        return;
    }
    const cdp3d::FormatScope formatScope(impl_->layout.format);
    if (impl_->bodyDepth != depth) {
        impl_->bodyDepth = depth;
        impl_->body.upload(cdp3d::buildPlayerBody(
            radioStyle().corner, radioStyle().thickness, depth,
            cdp3d::qualitySettings(impl_->painter.quality()).cornerSegments, impl_->layout.format));
    }
    impl_->painter.begin(viewProjection, eye, rotation, 0,
                         std::max(1.0f, impl_->painter.pixelScale()));
    impl_->painter.metal(impl_->body, glm::mat4(1), vec(color), false, roughness, 0.04f, 0, 0);
}

void RadioRenderer::setKnobDrag(const std::string& element, float degrees) {
    impl_->draggedKnob = element;
    impl_->dragDegrees = degrees;
}

bool RadioRenderer::needsFrame(const RadioView& view, double nowMs) const {
    if (!view.power) {
        return impl_->animating;
    }
    bool falling = false;
    for (const float level : impl_->levels) {
        falling = falling || level > 0;
    }
    (void)nowMs;
    return impl_->animating || impl_->blinking || impl_->nameScroll.moving || impl_->titleScroll.moving ||
           falling || view.state == StreamState::Live;
}

cdp3d::FrameStats RadioRenderer::stats() const { return impl_->painter.stats(); }

size_t RadioRenderer::gpuBytes() const { return impl_->painter.gpuBytes(); }

} // namespace radio3d
