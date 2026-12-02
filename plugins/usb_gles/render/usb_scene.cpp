#include "usb_scene.h"

#include "usb/surface/usb_interaction.h"
#include "usb/surface/usb_lcd.h"

#include "gles_core/anim.h"
#include "gles_core/geometry.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <map>

namespace usb3d {

using cdp3d::KeyPaint;
using cdp3d::Label;
using cdp3d::Mesh;
using cdp3d::Rgba;
using cdp3d::Surface;
using cdp3d::kSceneHeight;
using cdp3d::kSceneWidth;
using cdp3d::worldPoint;
using usbsurf::Bottom;
using usbsurf::Element;
using usbsurf::Kind;
using usbsurf::LcdFrame;
using usbsurf::Rect;
using usbsurf::Rgb;
using cdpusb::Screen;
using cdpusb::UsbView;

namespace {

constexpr float kThickness = 18.0f;
constexpr float kCorner = 14.0f;
constexpr float kLcdDepth = 8.0f;
constexpr float kCoverDepth = 6.0f;
constexpr float kKeyHeight = 12.0f;
constexpr float kModeHeight = 5.0f;
constexpr float kTravel = 6.0f;
constexpr float kPlateHeight = 6.0f;
constexpr double kScrollPauseMs = 1500;
constexpr float kScrollSpeed = 40.0f;      // unités par seconde
constexpr float kSpectrumFall = 40.0f;     // segments par seconde
constexpr double kBlinkLedMs = 250;        // 2 Hz
constexpr double kCoverFadeMs = 300;       // EF-COV-08

glm::vec3 vec(Rgb c) { return {c.r, c.g, c.b}; }

Rgba rgba(glm::vec3 c, float alpha = 1.0f) {
    const auto byte = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return {byte(c.x), byte(c.y), byte(c.z), byte(alpha)};
}

glm::vec4 color4(int r, int g, int b, float a = 1) { return {r / 255.0f, g / 255.0f, b / 255.0f, a}; }

float scrollOffset(float overflow, double elapsedMs) {
    if (overflow <= 0) {
        return 0;
    }
    const double travel = overflow / kScrollSpeed * 1000.0;
    const double phase = std::fmod(elapsedMs, 2 * kScrollPauseMs + travel);
    if (phase < kScrollPauseMs) {
        return 0;
    }
    return static_cast<float>(std::min(phase - kScrollPauseMs, travel) / 1000.0 * kScrollSpeed);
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

Look lookOf(cdp3d::Finish finish) {
    switch (finish) {
        case cdp3d::Finish::Black:
            return {{0.82f, 0.82f, 0.85f}, {0.86f, 0.86f, 0.89f}, 1.25f};
        case cdp3d::Finish::Silver:
            return {{0.14f, 0.14f, 0.16f}, {0.14f, 0.14f, 0.16f}, 1.0f};
        case cdp3d::Finish::Champagne:
        default:
            return {{0.27f, 0.20f, 0.10f}, {0.22f, 0.17f, 0.09f}, 1.0f};
    }
}

// Logo USB gravé : tige, tête en triangle, rond au pied, branches à rond et à carré
void drawUsbLogo(Surface& s, float w, float h, Rgba ink) {
    const float u = std::min(w, h) * 0.40f;
    const float cx = w / 2;
    const float cy = h / 2 - u * 0.10f;
    const float t = std::max(2.5f, u * 0.045f);
    const auto at = [&](float x, float y) { return std::pair<float, float>(cx + x * u, cy + y * u); };
    const auto line = [&](float x0, float y0, float x1, float y1) {
        const auto a0 = at(x0, y0);
        const auto a1 = at(x1, y1);
        s.line(a0.first, a0.second, a1.first, a1.second, t, ink);
    };
    line(0.0f, 0.55f, 0.0f, -0.78f);             // tige
    // Branche gauche : monte à gauche, se termine par un rond
    line(0.0f, 0.18f, -0.34f, -0.04f);
    line(-0.34f, -0.04f, -0.34f, -0.30f);
    {
        const auto c = at(-0.34f, -0.40f);
        s.arc(c.first, c.second, 0.10f * u, t, 0, 360, ink);
    }
    // Branche droite : se termine par un carré
    line(0.0f, -0.06f, 0.34f, -0.30f);
    line(0.34f, -0.30f, 0.34f, -0.40f);
    {
        const auto c = at(0.34f, -0.46f);
        s.fillRect(c.first - 0.09f * u, c.second - 0.09f * u, 0.18f * u, 0.18f * u, ink);
    }
    // Tête de la tige : triangle
    {
        const auto tip = at(0.0f, -0.98f);
        for (int i = 0; i < 12; ++i) {
            const float k = i / 11.0f;
            const float half = 0.13f * u * k;
            s.fillRect(tip.first - half, tip.second + k * 0.22f * u, 2 * half, 0.22f * u / 11.0f + 1.0f, ink);
        }
    }
    // Pied : disque plein
    {
        const auto c = at(0.0f, 0.55f);
        s.arc(c.first, c.second, 0.07f * u, 0.14f * u, 0, 360, ink);
    }
}

} // namespace

struct UsbRenderer::Impl {
    usbsurf::FacadeLayout layout;
    UsbStyle style;
    Look look;
    cdp3d::Painter painter;
    bool ready{false};

    Mesh face, lips, screws, spectrumBars, body;
    float bodyDepth{0};
    std::map<std::string, std::unique_ptr<Label>> labels;
    std::map<std::string, cdp3d::Tween> presses;
    std::map<std::string, bool> held;
    Scroll textScroll;

    cdp3d::Texture coverTexture;
    uint64_t coverRevision{0};
    bool coverImage{false};
    int coverWidth{0}, coverHeight{0};
    double coverSince{-1e9};

    std::vector<float> levels;
    double levelsAt{0};
    bool animating{false};
    bool blinking{false};
    double now{0};

    Impl(usbsurf::FacadeLayout l, UsbStyle s)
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

    enum class Align { Left, Center, Right };

    // Texte TrueType posé sur la façade ; redessiné quand il change
    void text(const std::string& id, const Rect& r, float z, const std::string& value, float size,
              float spacing, glm::vec3 color, Align align = Align::Center, float opacity = 1) {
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
        painter.image(r, z, out.texture, opacity, false);
    }

    // ---------------------------------------------------------- création
    bool create(cdp3d::Quality quality, std::string& error) {
        const int segments = quality == cdp3d::Quality::Low ? 4 : 8;
        std::vector<cdp3d::Opening> openings;
        const Element* lcd = layout.first(Kind::Lcd);
        const Element* cover = layout.first(Kind::Cover);
        openings.push_back({{lcd->rect.cx(), kSceneHeight - lcd->rect.cy()}, lcd->rect.w,
                            lcd->rect.h, 6, kLcdDepth, 0});
        openings.push_back({{cover->rect.cx(), kSceneHeight - cover->rect.cy()}, cover->rect.w,
                            cover->rect.h, 6, kCoverDepth, 0});
        cdp3d::PainterStyle painted;
        painted.finish = style.finish;
        painted.textureDir = style.textureDir;
        const int occlusionSize = quality == cdp3d::Quality::Low ? 512 : 1024;
        if (!painter.create(quality, painted, cdp3d::usbIconAtlas(128), cdp3d::kUsbIconColumns,
                            cdp3d::kUsbIconRows,
                            cdp3d::facadeOcclusion(occlusionSize, occlusionSize / 2, openings), "",
                            error)) {
            return false;
        }
        const cdp3d::PlateMeshes plate =
            cdp3d::piercedPlate(openings, kCorner, 3, kThickness, 5, segments);
        face.upload(plate.face);
        lips.upload(plate.lips);
        cdp3d::MeshData heads;
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Screw) {
                heads.append(cdp3d::screwHead({e.rect.cx(), kSceneHeight - e.rect.cy()}, e.radius));
            }
        }
        if (!heads.indices.empty()) {
            screws.upload(heads);
        }
        const Rect& zone = layout.lcd.bottomZone;
        spectrumBars.upload(cdp3d::equalizerMesh({lcd->rect.x + zone.x, lcd->rect.y + zone.y, zone.w, zone.h},
                                                 layout.lcd.columns, layout.lcd.rows));
        ready = true;
        return true;
    }

    void destroy() {
        face.destroy();
        lips.destroy();
        screws.destroy();
        spectrumBars.destroy();
        body.destroy();
        bodyDepth = 0;
        labels.clear();
        coverTexture.destroy();
        coverRevision = 0;
        coverImage = false;
        painter.destroy();
        ready = false;
    }

    float press(const std::string& command, const UsbView& view) {
        const bool down = view.button(command).pressed;
        cdp3d::Tween& tween = presses[command];
        bool& was = held[command];
        if (down != was) {
            was = down;
            tween.to(down ? 1.0f : 0.0f, now, down ? 70.0f : 160.0f,
                     down ? cdp3d::Curve::CubicOut : cdp3d::Curve::Spring, down ? 0 : 0.08f);
        }
        animating = animating || tween.active(now);
        return tween.value(now);
    }

    // ---------------------------------------------------------- plaque
    void drawPlate() {
        painter.metal(face, glm::mat4(1), painter.surfaceColor(0.93f), true, 0.35f, 0.6f, 0.9f, 1.0f);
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
            painter.metal(painter.plate(e.rect.w, e.rect.h, 8, 4, kPlateHeight, -1),
                          glm::translate(glm::mat4(1), worldPoint({e.rect.cx(), e.rect.cy()}, 0)),
                          painter.surfaceColor(0.97f), true, 0.35f, 0.6f, 0, 0.9f);
        }
    }

    glm::vec3 litInk() const {
        const glm::vec3 accent = vec(layout.lcdColor);
        return style.finish == cdp3d::Finish::Black ? glm::mix(accent, glm::vec3(1), 0.35f)
                                                    : accent * 0.72f;
    }

    // Port USB-A en creux (85 x 35 unités : 12,5 x 5,1 mm à l'échelle de 150 mm), avec
    // sa languette portant quatre contacts
    void drawPort(const Element& e) {
        const float z = kPlateHeight + 0.15f;
        const Rect r = e.rect;
        painter.shadow(r.inset(-8), z - 0.05f, 0.30f);
        painter.solid(r.inset(-3), z, color4(196, 196, 202), 0.55f);       // lèvre métallique
        painter.solid(r.inset(-1), z + 0.05f, color4(60, 60, 66));
        painter.solid(r, z + 0.1f, color4(5, 5, 7));                        // cavité
        const Rect inner = r.inset(3.0f);
        painter.solid({inner.x, inner.y, inner.w, inner.h * 0.30f}, z + 0.15f, color4(16, 16, 20));
        // Languette, plus claire que le fond, portant quatre contacts dorés
        const Rect tongue{inner.x + 5, inner.cy() - 3.5f, inner.w - 10, 9.5f};
        painter.solid(tongue, z + 0.2f, color4(120, 120, 128));
        painter.solid({tongue.x, tongue.y + tongue.h - 1.4f, tongue.w, 1.4f}, z + 0.25f, color4(40, 40, 46));
        const float step = tongue.w / 4;
        for (int i = 0; i < 4; ++i) {
            painter.solid({tongue.x + step * i + step * 0.18f, tongue.y + 1.6f, step * 0.64f, 4.2f},
                          z + 0.3f, color4(214, 178, 84));
        }
    }

    void drawActivityLed(const Element& e, const UsbView& view) {
        glm::vec3 color(0.20f, 0.90f, 0.38f);
        float intensity = 0;
        switch (view.led) {
            case cdpusb::LedState::Off:
                break;
            case cdpusb::LedState::Steady:
                intensity = 1;
                break;
            case cdpusb::LedState::Blink: {
                blinking = true;
                intensity = std::fmod(now, 2 * kBlinkLedMs) < kBlinkLedMs ? 1.0f : 0.0f;
                break;
            }
            case cdpusb::LedState::Error:
                color = vec(layout.error);
                intensity = 1;
                break;
        }
        painter.led(e.center(), kPlateHeight + 0.6f, e.radius, color, view.power ? intensity : 0.0f);
    }

    // Texte en matrice de points sur la plaque : « CLE : MUSIQUE-NAS »
    void drawKeyName(const Element& e, const UsbView& view) {
        std::string value;
        if (view.power) {
            value = view.hasKey ? "CLE : " + usbsurf::lcdText(view.keyName) : "AUCUNE CLE";
        }
        if (value.empty()) {
            return;
        }
        const float pitch = 2.1f;
        while (value.size() > 4 && cdp3d::lcd::matrixWidth(value, pitch) > e.rect.w) {
            value.pop_back();
        }
        Label& out = label("nom-cle");
        if (out.begin(value, e.rect.w, e.rect.h, painter.pixelScale())) {
            const glm::vec3 colour = vec(layout.lcdColor);
            cdp3d::lcd::drawMatrix(out.surface, value, 0, (e.rect.h - 7 * pitch) / 2, pitch,
                                   rgba(colour));
            out.commit();
        }
        const Rect back = e.rect.inset(-4);
        painter.solid(back, kPlateHeight + 0.2f, color4(6, 6, 9), 1);
        painter.image(e.rect, kPlateHeight + 0.6f, out.texture, 1, true);
    }

    void drawMarkings(const UsbView& view) {
        for (const Element& e : layout.elements) {
            const float z = kPlateHeight + 0.4f;
            if (e.kind == Kind::Engraving) {
                text(e.id, e.rect, z, e.text, e.size, e.spacing, look.ink, Align::Center, 0.92f);
            } else if (e.kind == Kind::Port) {
                drawPort(e);
            } else if (e.kind == Kind::Led) {
                drawActivityLed(e, view);
            } else if (e.kind == Kind::KeyName) {
                drawKeyName(e, view);
            }
        }
    }

    // ---------------------------------------------------------- afficheur
    void line(const std::string& id, const Rect& window, float centerY, float pitch, float left,
              float width, const std::string& value, glm::vec3 color, float z, Align align,
              Scroll* scroll, float opacity = 1) {
        if (value.empty() || width <= 0) {
            return;
        }
        const std::string ascii = usbsurf::lcdText(value);
        const float full = cdp3d::lcd::matrixWidth(ascii, pitch);
        float offset = 0;
        if (scroll) {
            offset = scrollOffset(full - width, scroll->elapsed(ascii, now));
            scroll->moving = full > width;
        }
        const Rect area{window.x + left, window.y + centerY - 3.5f * pitch - 1, width, 7 * pitch + 2};
        Label& out = label(id);
        const std::string key = ascii + '|' + std::to_string(static_cast<int>(offset * 4)) + '|' +
                                std::to_string(static_cast<int>(align)) +
                                std::to_string(rgba(color).b);
        if (out.begin(key, area.w, area.h, painter.pixelScale())) {
            float x = 0;
            if (full <= width) {
                x = align == Align::Right ? width - full : align == Align::Center ? (width - full) / 2 : 0;
            }
            cdp3d::lcd::drawMatrix(out.surface, ascii, x - offset, 1, pitch, rgba(color));
            out.commit();
        }
        painter.image(area, z, out.texture, opacity, true);
    }

    void updateLevels(const UsbView& view) {
        const double elapsed = std::clamp(now - levelsAt, 0.0, 200.0);
        levelsAt = now;
        const size_t columns = static_cast<size_t>(layout.lcd.columns);
        levels.resize(columns, 0.0f);
        for (size_t i = 0; i < columns; ++i) {
            float target = 0;
            if (view.power && !view.spectrum.empty()) {
                target = static_cast<float>(view.spectrum[i * view.spectrum.size() / columns]);
            }
            const float falling = levels[i] - kSpectrumFall * static_cast<float>(elapsed / 1000.0);
            levels[i] = view.power ? std::max(target, falling) : 0.0f;
        }
    }

    void drawLcd(const UsbView& view) {
        const Element& e = *layout.first(Kind::Lcd);
        const Rect window = e.rect;
        const usbsurf::LcdLayout& lcd = layout.lcd;
        const LcdFrame frame = usbsurf::lcdFrame(view);
        const glm::vec3 colour = frame.error ? vec(layout.error) : vec(layout.lcdColor);
        const glm::vec3 background = colour * 0.028f + glm::vec3(0.012f, 0.013f, 0.016f);
        const float floor = -kLcdDepth;
        painter.solid(window.inset(-1), floor, glm::vec4(frame.lit ? background : glm::vec3(0.012f), 1));
        if (!frame.lit) {
            return;
        }
        const float z = floor + 0.6f;
        const float inner = window.w - 2 * lcd.margin;
        const bool hideState = frame.blinkState && std::fmod(now, 1000.0) >= 500.0;
        blinking = blinking || frame.blinkState;
        const float rightWidth = frame.stateRight.empty() ? 0 : inner * 0.38f;
        line("lcd-etat", window, lcd.state.y, lcd.state.dot, lcd.margin, inner - rightWidth,
             hideState ? std::string() : frame.stateLeft, colour, z, Align::Left, nullptr, 0.9f);
        if (rightWidth > 0) {
            line("lcd-droite", window, lcd.state.y, lcd.state.dot, lcd.margin + inner - rightWidth,
                 rightWidth, frame.stateRight, colour, z, Align::Right, nullptr, 0.8f);
        }
        if (frame.bottom == Bottom::Bar && !frame.text.empty()) {
            line("lcd-valeur", window, lcd.text.y, lcd.text.dot, lcd.margin, inner, frame.text, colour,
                 z, Align::Left, nullptr);
        } else {
            if (frame.framed) {
                painter.solid({window.x + lcd.margin - 6, window.y + lcd.text.y - 3.5f * lcd.text.dot - 5,
                               inner + 12, 7 * lcd.text.dot + 10},
                              z - 0.1f, glm::vec4(colour, 1), 0.16f);
            }
            line("lcd-texte", window, lcd.text.y, lcd.text.dot, lcd.margin, inner, frame.text, colour,
                 z, Align::Left, frame.scrolls ? &textScroll : nullptr, 0.95f);
        }
        drawBottom(frame, view, window, z, colour);
    }

    void drawBottom(const LcdFrame& frame, const UsbView& view, const Rect& window, float z,
                    const glm::vec3& colour) {
        const usbsurf::LcdLayout& lcd = layout.lcd;
        const Rect zone{window.x + lcd.bottomZone.x, window.y + lcd.bottomZone.y, lcd.bottomZone.w,
                        lcd.bottomZone.h};
        switch (frame.bottom) {
            case Bottom::Spectrum:
            case Bottom::SpectrumOff:
                if (frame.bottom == Bottom::Spectrum) {
                    updateLevels(view);
                    painter.equalizer(spectrumBars, glm::translate(glm::mat4(1), {0.0f, 0.0f, z}),
                                      levels, lcd.columns, lcd.rows, colour);
                    for (const float level : levels) {
                        animating = animating || level > 0;
                    }
                } else {
                    levelsAt = now;
                    std::fill(levels.begin(), levels.end(), 0.0f);
                }
                break;
            case Bottom::Progress:
            case Bottom::Bar: {
                const Rect track{zone.x, zone.y + zone.h / 2 - 5, zone.w, 10};
                painter.solid(track, z, glm::vec4(colour * 0.16f, 1));
                const float filled = track.w * std::clamp(frame.fraction, 0.0f, 1.0f);
                if (filled >= 1) {
                    painter.solid({track.x, track.y, filled, track.h}, z + 0.1f,
                                  glm::vec4(colour * 0.82f, 1));
                }
                break;
            }
            case Bottom::ProgressIndeterminate: {
                const Rect track{zone.x, zone.y + zone.h / 2 - 5, zone.w, 10};
                painter.solid(track, z, glm::vec4(colour * 0.16f, 1));
                const float block = track.w * 0.22f;
                const float phase = static_cast<float>(std::fmod(now, 1400.0) / 1400.0);
                const float x = track.x + (track.w - block) * (0.5f - 0.5f * std::cos(phase * 6.2832f));
                painter.solid({x, track.y, block, track.h}, z + 0.1f, glm::vec4(colour * 0.82f, 1));
                animating = true;
                break;
            }
            case Bottom::None:
                break;
        }
        // Voisines dans la liste de navigation
        float listY = zone.y + 12;
        for (const std::string& entry : frame.list) {
            line("lcd-liste" + std::to_string(static_cast<int>(listY)), window, listY - window.y,
                 2.2f, lcd.margin, window.w - 2 * lcd.margin, entry, colour, z, Align::Left, nullptr,
                 0.55f);
            listY += 22;
        }
        const float baseY = lcd.bottom.y;
        const float width = window.w - 2 * lcd.margin;
        if (!frame.bottomLeft.empty()) {
            line("lcd-bas-gauche", window, baseY, lcd.bottom.dot, lcd.margin, width * 0.7f,
                 frame.bottomLeft, colour, z, Align::Left, nullptr, 0.8f);
        }
        if (!frame.bottomRight.empty()) {
            line("lcd-bas-droite", window, baseY, lcd.bottom.dot, lcd.margin + width * 0.7f,
                 width * 0.3f, frame.bottomRight, colour, z, Align::Right, nullptr, 0.8f);
        }
    }

    // ---------------------------------------------------------- pochette
    void drawCover(const UsbView& view) {
        const Element& e = *layout.first(Kind::Cover);
        const Rect window = e.rect;
        const float floor = -kCoverDepth;
        painter.solid(window.inset(-1), floor, view.power ? color4(14, 14, 17) : color4(8, 8, 8));
        if (view.coverRevision != coverRevision) {
            coverRevision = view.coverRevision;
            coverImage = false;
            coverSince = now;
            if (view.cover && view.cover->width > 0 && view.cover->height > 0) {
                coverTexture.upload(view.cover->width, view.cover->height, view.cover->rgba.data(),
                                    cdp3d::Wrap::Clamp, true);
                coverImage = true;
                coverWidth = view.cover->width;
                coverHeight = view.cover->height;
            }
        }
        if (!view.power) {
            return;
        }
        const float fade = static_cast<float>(std::clamp((now - coverSince) / kCoverFadeMs, 0.0, 1.0));
        animating = animating || fade < 1;
        if (coverImage) {
            const float scale = std::min(window.w / coverWidth, window.h / coverHeight);
            const float w = coverWidth * scale;
            const float h = coverHeight * scale;
            painter.image({window.cx() - w / 2, window.cy() - h / 2, w, h}, floor + 0.8f,
                          coverTexture, fade);
            return;
        }
        // Sans pochette : logo USB gravé, et le nom de l'album s'il y en a un
        Label& logo = label("logo-usb");
        const glm::vec3 colour = vec(layout.lcdColor);
        if (logo.begin("logo" + std::to_string(rgba(colour).b), window.w, window.h, painter.pixelScale())) {
            drawUsbLogo(logo.surface, window.w, window.h, rgba(colour, 0.55f));
            logo.commit();
        }
        painter.image(window, floor + 0.8f, logo.texture, 1);
        if (!view.album.empty() && view.hasKey) {
            text("pochette-album", {window.x + 14, window.y + window.h - 52, window.w - 28, 34},
                 floor + 1.0f, view.album, 19, 1.5f, glm::vec3(0.82f), Align::Center, 0.9f);
        }
    }

    // ---------------------------------------------------------- touches
    glm::vec3 keyTint() const { return painter.finishTint(0.95f * look.keyTone); }

    void drawKey(const Element& e, const UsbView& view) {
        const bool mode = e.kind == Kind::ModeKey;
        // Les touches de mode sont posées sur la plaque en relief
        const float base = mode ? kPlateHeight : 0.0f;
        const float amount = press(e.command, view);
        const float height = mode ? kModeHeight : kKeyHeight;
        const float travel = mode ? kTravel * 0.5f : kTravel;
        const float sink = std::clamp(amount, -0.2f, 1.0f) * travel;
        painter.shadow(e.rect.inset(-9).inset(4 * std::max(amount, 0.0f)), base + 0.12f,
                       0.40f - 0.12f * std::clamp(amount, 0.0f, 1.0f));
        const bool caption = !e.text.empty() && !mode;
        const bool wide = e.rect.w > e.rect.h * 1.6f && e.rect.h < 52;
        KeyPaint paint;
        paint.size = {e.rect.w, e.rect.h};
        paint.icon = e.icon.empty() ? -1 : cdp3d::usbIconIndex(e.icon);
        paint.iconCenter = {0.5f, 0.5f};
        paint.iconSize = std::min(e.rect.h * 0.62f, e.rect.w * 0.62f);
        if (paint.icon >= 0 && caption && wide) {
            paint.iconCenter = {0.30f, 0.5f};
            paint.iconSize = std::min(e.rect.h * 0.70f, e.rect.w * 0.30f);
        }
        paint.press = std::clamp(amount, 0.0f, 1.0f);
        paint.color = keyTint();
        paint.concentric = !mode;
        paint.sheen = mode ? 0.2f : 0.45f;
        const bool isPower = e.command == "power";
        const bool lit = view.power && view.bluetooth;
        paint.ledOn = litInk();
        paint.ledOff = look.keyInk;
        paint.led = (view.power && !isPower && !mode && e.command != "bluetooth") ? 1.0f : 0.0f;
        if (e.command == "bluetooth") {
            paint.led = lit ? 1.0f : 0.0f;
        }
        if (isPower) {
            paint.led = view.power ? 1.0f : 0.0f;
            paint.ledOff = glm::mix(look.keyInk, paint.ledOn, 0.35f);   // seul voyant en veille
        }
        const float topZ = base + height - sink;
        const Rect r = e.rect;
        painter.key(painter.plate(r.w, r.h, mode ? 5.0f : 9.0f, mode ? 1.5f : 2.5f, height, -3),
                    glm::translate(glm::mat4(1), worldPoint({r.cx(), r.cy()}, base - sink)), paint);
        const bool backlit = view.power;
        const glm::vec3 ink = backlit && !isPower ? litInk() : look.keyInk;
        const float textZ = topZ + 0.4f;
        if (caption && wide) {
            text(e.id + "-texte", {r.x + r.w * 0.48f, r.y, r.w * 0.46f, r.h}, textZ, e.text, 12.5f, 2,
                 ink, Align::Left);
        }
        if (mode) {
            const bool on = view.button(e.command).on;
            painter.led({r.x + 12, r.cy()}, textZ - 0.2f, 3.0f, litInk() * 1.2f, on ? 1.0f : 0.0f);
            text(e.id + "-texte", {r.x + 20, r.y, r.w - 24, r.h}, textZ, e.text, 12, 1.4f, ink,
                 Align::Center);
        }
    }

    // Curseur de volume : rainure en creux, poignée en relief, touche muet (§9.7)
    void drawSlider(const UsbView& view) {
        const usbsurf::SliderLayout& s = layout.slider;
        if (!s.present()) {
            return;
        }
        // Rainure et sa partie « pleine »
        painter.shadow(s.groove.inset(-6), 0.10f, 0.35f);
        painter.solid(s.groove.inset(-1.5f), 0.25f, color4(12, 12, 15));
        painter.solid(s.groove, 0.35f, color4(30, 30, 35));
        const int shown = view.muted ? 0 : view.volume;
        const float knobY = usbsurf::sliderKnobCenterY(s, view.volume);
        if (view.power) {
            const float filled = s.groove.y + s.groove.h - knobY;
            painter.solid({s.groove.x + 1, knobY, s.groove.w - 2, filled}, 0.45f,
                          glm::vec4(litInk() * (view.muted ? 0.35f : 0.9f), 1));
        }
        (void)shown;
        // Poignée : métal brossé, repère central
        const float grip = press("slider", view);
        const Rect knob{s.groove.cx() - s.knobWidth / 2, knobY - s.knobHeight / 2, s.knobWidth,
                        s.knobHeight};
        painter.shadow(knob.inset(-6), 0.12f, 0.45f);
        painter.metal(painter.plate(knob.w, knob.h, 5, 2, 9.0f - 1.5f * grip, -2),
                      glm::translate(glm::mat4(1), worldPoint({knob.cx(), knob.cy()}, 0)),
                      painter.finishTint(0.98f * look.keyTone), false, 0.28f, 0.5f, 0, 0.5f, false);
        painter.solid({knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f, vecColor(look.ink), 0.8f);
        // Touche muet
        const float amount = press("mute", view);
        const Rect r = s.mute;
        const float sink = std::clamp(amount, 0.0f, 1.0f) * 3;
        painter.shadow(r.inset(-6), 0.10f, 0.30f);
        KeyPaint paint;
        paint.size = {r.w, r.h};
        paint.icon = cdp3d::usbIconIndex(view.muted && view.power ? "speaker_off" : "speaker");
        paint.iconSize = r.h * 0.8f;
        paint.press = std::clamp(amount, 0.0f, 1.0f);
        paint.color = keyTint();
        paint.ledOn = litInk();
        paint.ledOff = look.keyInk;
        paint.led = view.power && view.muted ? 1.0f : 0.0f;
        paint.sheen = 0.3f;
        painter.key(painter.plate(r.w, r.h, 6, 1.8f, 6.0f, -2),
                    glm::translate(glm::mat4(1), worldPoint({r.cx(), r.cy()}, -sink)), paint);
    }

    static glm::vec4 vecColor(glm::vec3 c) { return glm::vec4(c, 1); }

    void drawControls(const UsbView& view) {
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Key || e.kind == Kind::ModeKey) {
                drawKey(e, view);
            }
        }
        drawSlider(view);
    }

    void draw(const UsbView& view, const glm::vec3& eye) {
        painter.setDim(0);
        drawPlate();
        drawLcd(view);
        painter.glass(layout.first(Kind::Lcd)->rect, 0.4f, eye);
        drawCover(view);
        painter.glass(layout.first(Kind::Cover)->rect, 0.4f, eye);
        drawMarkings(view);
        drawControls(view);
    }
};

UsbRenderer::UsbRenderer(usbsurf::FacadeLayout layout, UsbStyle style)
    : impl_(std::make_unique<Impl>(std::move(layout), std::move(style))) {}
UsbRenderer::~UsbRenderer() = default;

bool UsbRenderer::create(cdp3d::Quality quality, std::string& error) {
    destroy();
    return impl_->create(quality, error);
}

void UsbRenderer::destroy() { impl_->destroy(); }

const usbsurf::FacadeLayout& UsbRenderer::layout() const { return impl_->layout; }

bool UsbRenderer::finishMapped() const { return impl_->painter.mapped(); }

void UsbRenderer::draw(const UsbView& view, const glm::mat4& viewProjection, const glm::vec3& eye,
                       const glm::mat4& rotation, float pixelScale, double nowMs) {
    if (!impl_->ready) {
        return;
    }
    impl_->now = nowMs;
    impl_->animating = false;
    impl_->blinking = false;
    impl_->painter.begin(viewProjection, eye, rotation, 0, pixelScale);
    impl_->draw(view, eye);
}

void UsbRenderer::render(const UsbView& view, const cdp3d::Camera& camera,
                         const cdp3d::Viewport& viewport, double nowMs) {
    using cdp3d::gl;
    gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const int width = static_cast<int>(std::lround(kSceneWidth * viewport.scale));
    const int height = static_cast<int>(std::lround(kSceneHeight * viewport.scale));
    const int left = static_cast<int>(std::lround(viewport.offsetX));
    const int bottom = viewport.windowHeight - height - static_cast<int>(std::lround(viewport.offsetY));
    gl.Viewport(left, bottom, width, height);
    impl_->painter.stats() = {};
    draw(view, camera.viewProjection(), camera.eye(), glm::mat4(1), std::max(0.5f, viewport.scale),
         nowMs);
}

void UsbRenderer::drawBody(const glm::mat4& viewProjection, const glm::vec3& eye,
                           const glm::mat4& rotation, float depth, Rgb color, float roughness) {
    if (!impl_->ready) {
        return;
    }
    if (impl_->bodyDepth != depth) {
        impl_->bodyDepth = depth;
        impl_->body.upload(cdp3d::buildPlayerBody(
            kCorner, kThickness, depth, impl_->painter.quality() == cdp3d::Quality::Low ? 4 : 8));
    }
    impl_->painter.begin(viewProjection, eye, rotation, 0, std::max(1.0f, impl_->painter.pixelScale()));
    impl_->painter.metal(impl_->body, glm::mat4(1), vec(color), false, roughness, 0.04f, 0, 0);
}

bool UsbRenderer::needsFrame(const UsbView& view, double nowMs) const {
    (void)nowMs;
    if (!view.power) {
        return impl_->animating;
    }
    bool falling = false;
    for (const float level : impl_->levels) {
        falling = falling || level > 0;
    }
    return impl_->animating || impl_->blinking || impl_->textScroll.moving || falling;
}

cdp3d::FrameStats UsbRenderer::stats() const { return impl_->painter.stats(); }

size_t UsbRenderer::gpuBytes() const { return impl_->painter.gpuBytes(); }

} // namespace usb3d
