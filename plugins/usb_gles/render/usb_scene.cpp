#include "usb_scene.h"

#include "core/transport_leds.h"
#include "plugins/common/text_utils.h"
#include "usb/messages/messages.h"
#include "usb/ui/blank_cd.h"
#include "usb/surface/usb_carousel.h"
#include "usb/surface/usb_interaction.h"
#include "usb/surface/usb_lcd.h"

#include "gles_core/anim.h"
#include "gles_core/scene_colors.h"
#include "gles_core/finish.h"
#include "gles_core/geometry.h"
#include "gles_core/ui_assets.h"
#include "usb/surface/usb_style.h"
#include "gles_core/ui_settings.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace usb3d {

using cdp3d::KeyPaint;
using cdp3d::Label;
using cdp3d::Mesh;
using cdp3d::Rgba;
using cdp3d::Surface;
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
    const double travel = overflow / usbsurf::usbStyle().scrollSpeed * 1000.0;
    const double phase = std::fmod(elapsedMs, 2 * usbsurf::usbStyle().scrollPauseMs + travel);
    if (phase < usbsurf::usbStyle().scrollPauseMs) {
        return 0;
    }
    return static_cast<float>(std::min(phase - usbsurf::usbStyle().scrollPauseMs, travel) / 1000.0 * usbsurf::usbStyle().scrollSpeed);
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
    Mesh volumeSkirt, volumeCap;
    cdp3d::KnobMeshes volumeKnob;
    Mesh topPlate, portWalls, keyBody, keyConnector;   // plaque en relief percée, cavité, clé
    std::string portPlateId;
    usbsurf::KeyPose keyPose;
    std::string keyName;
    float bodyDepth{0};
    std::map<std::string, std::unique_ptr<Label>> labels;
    std::map<std::string, cdp3d::Tween> presses;
    std::map<std::string, bool> held;
    Scroll textScroll, artistScroll, titleScroll, albumScroll;

    cdp3d::Texture coverTexture;
    uint64_t coverRevision{0};
    bool coverImage{false};
    int coverWidth{0}, coverHeight{0};
    double coverSince{-1e9};

    std::vector<float> levels;
    double levelsAt{0};
    bool animating{false};
    bool blinking{false};
    cdp::TransportLeds transportLeds;   // voyants Précédent / Lecture / Suivant / Arrêt (§0.1)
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
    // Texte qui dépasse la zone : réduit pour y tenir ; avec `ellipsis`, la police reste fixe et le
    // texte est tronqué par « … », la largeur en pixels, points de suspension compris, restant
    // dans la zone visible (liste des pistes)
    static std::string ellipsize(cdp3d::TrueTypeFont& font, const std::string& value, float size,
                                 float spacing, float maxWidth) {
        return cdpui::ellipsizeToWidth(value, maxWidth, [&](const std::string& s) {
            return font.textWidth(s, size, spacing);
        });
    }

    void text(const std::string& id, const Rect& r, float z, const std::string& value, float size,
              float spacing, glm::vec3 color, Align align = Align::Center, float opacity = 1,
              bool ellipsis = false, bool glow = false) {
        if (value.empty()) {
            return;
        }
        Label& out = label(id);
        const Rgba ink = rgba(color);
        const std::string key = value + std::to_string(ink.r * 65536 + ink.g * 256 + ink.b) + (glow ? "*" : "");
        if (out.begin(key, r.w, r.h, painter.pixelScale())) {
            cdp3d::TrueTypeFont& font = painter.font();
            float fit = size;
            std::string shown = value;
            float width = font.textWidth(value, fit, spacing);
            if (width > r.w && ellipsis) {
                shown = ellipsize(font, value, fit, spacing, r.w);
                width = font.textWidth(shown, fit, spacing);
            } else if (width > r.w) {
                fit = std::max(6.0f, fit * r.w / width);
                width = font.textWidth(value, fit, spacing);
            }
            const float x = align == Align::Left    ? 0
                            : align == Align::Right ? r.w - width
                                                    : (r.w - width) / 2;
            if (glow) {
                // Titre en cours : halo bleu autour d'un texte gras (tracé deux fois, décalé d'un pixel)
                const Rgba blue = rgba(glm::vec3(0.25f, 0.55f, 1.0f));
                for (const float radius : {3.0f, 2.0f}) {
                    for (int a = 0; a < 12; ++a) {
                        const float angle = 0.5235988f * a;
                        font.draw(out.surface, shown, x + radius * std::cos(angle),
                                  r.h / 2 + radius * std::sin(angle), fit, blue, spacing);
                    }
                }
                font.draw(out.surface, shown, x + 1.0f, r.h / 2, fit, ink, spacing);
            }
            font.draw(out.surface, shown, x, r.h / 2, fit, ink, spacing);
            out.commit();
        }
        painter.image(r, z, out.texture, opacity, false);
    }

    // ---------------------------------------------------------- clé (EF-ANI-01)
    // Repère de la clé : origine à l'extrémité du connecteur, z vers l'utilisateur (la clé
    // s'enfonce dans -z), y vers le haut. Le connecteur occupe z de 0 à sa longueur, le corps
    // le prolonge
    float keyUnit(float mm) const { return mm * usbsurf::kUnitsPerMm; }

    void buildKey(int segments) {
        const usbsurf::KeySequenceConfig& k = layout.sequence;
        const float cl = keyUnit(k.connectorLengthMm);
        const float bw = keyUnit(k.bodyWidthMm);
        const float bt = keyUnit(k.bodyThicknessMm);
        keyConnector.upload(cdp3d::extrudedPlate(keyUnit(k.connectorWidthMm), keyUnit(k.connectorThicknessMm),
                                                 3.0f, 1.5f, cl, 0, segments));
        keyBody.upload(cdp3d::extrudedPlate(bw, bt, std::min(bw, bt) * 0.28f, 5.0f,
                                            cl + keyUnit(k.bodyLengthMm), cl, segments));
    }

    glm::mat4 keyModel() const {
        const Element& port = *layout.first(Kind::Port);
        return glm::translate(glm::mat4(1),
                              {port.rect.cx(), layout.format.height - port.rect.cy() + keyUnit(keyPose.arcMm),
                               keyUnit(keyPose.distanceMm)});
    }

    void drawInsertedKey() {
        if (!layout.first(Kind::Port) || !keyPose.visible || keyPose.alpha <= 0 || keyBody.vertexCount() == 0) {
            return;
        }
        const usbsurf::KeySequenceConfig& k = layout.sequence;
        const glm::mat4 model = keyModel();
        const float cl = keyUnit(k.connectorLengthMm);
        const float bl = keyUnit(k.bodyLengthMm);
        const float ct = keyUnit(k.connectorThicknessMm);
        const float cw = keyUnit(k.connectorWidthMm);
        const float bt = keyUnit(k.bodyThicknessMm);
        const float alpha = std::clamp(keyPose.alpha, 0.0f, 1.0f);
        const glm::mat4 flat = glm::rotate(glm::mat4(1), -1.5707963f, {1, 0, 0});   // face vers +y
        // Corps : plastique noir satiné ; connecteur : métal clair
        painter.matte(keyBody, model, {0.055f, 0.055f, 0.062f}, alpha);
        painter.metal(keyConnector, model, {0.80f, 0.81f, 0.84f}, false, 0.22f, 0.25f, 0.0f, 0.7f,
                      false, alpha);
        // Les deux fenêtres du connecteur, sur sa face supérieure
        for (const float side : {-1.0f, 1.0f}) {
            painter.quadMesh(glm::scale(glm::translate(model, {side * cw * 0.22f, ct / 2 + 0.3f, cl * 0.45f}) * flat,
                                        {cw * 0.28f, cl * 0.42f, 1.0f}),
                             {0.03f, 0.03f, 0.035f, 1}, alpha);
        }
        // Nom de la clé gravé en clair sur le dessus du corps, lu dans le sens de la longueur
        if (!keyName.empty()) {
            const float w = bl - 60;
            const float h = std::min(bt * 0.5f, 34.0f);
            Label& out = label("cle-3d");
            const Rgba ink = rgba(cdp3d::color3("encre_usb"));
            if (out.begin(keyName, w, h, painter.pixelScale())) {
                cdp3d::TrueTypeFont& font = painter.font();
                float fit = h * 0.62f;
                const float width = font.textWidth(keyName, fit, 1.0f);
                if (width > w) {
                    fit = std::max(5.0f, fit * w / width);
                }
                const float used = std::min(width, w);
                font.draw(out.surface, keyName, (w - used) / 2, h / 2, fit, ink, 1.0f);
                out.commit();
            }
            const glm::mat4 base =
                glm::translate(model, {0.0f, bt / 2 + 0.4f, cl + bl / 2 + 10.0f}) * flat *
                glm::rotate(glm::mat4(1), 1.5707963f, {0, 0, 1});
            painter.image({-w / 2, layout.format.height - h / 2, w, h}, 0.0f, out.texture, alpha, false, base);
        }
        // LED de 2 mm à l'arrière du corps
        const glm::mat4 ledBase = glm::translate(model, {0.0f, bt / 2 + 0.2f, cl + bl - 34.0f}) * flat;
        painter.led({0.0f, layout.format.height}, 0.0f, keyUnit(k.ledDiameterMm) / 2, {0.20f, 0.90f, 0.38f},
                    keyPose.ledOn ? 1.0f : 0.0f, ledBase);
    }

    // ---------------------------------------------------------- création
    bool create(cdp3d::Quality quality, std::string& error) {
        const cdp3d::FormatScope formatScope(layout.format);
        const int segments = cdp3d::qualitySettings(quality).cornerSegments;
        std::vector<cdp3d::Opening> openings;
        const Element* lcd = layout.first(Kind::Lcd);
        const Element* cover = layout.first(Kind::Cover);
        openings.push_back({{lcd->rect.cx(), layout.format.height - lcd->rect.cy()}, lcd->rect.w,
                            lcd->rect.h, 6, usbsurf::usbStyle().lcdDepth, 0});
        // Afficheur riche (Android) : la pochette est une vignette posée dans l'afficheur, non une
        // ouverture de la façade
        if (!layout.lcd.rich) {
            openings.push_back({{cover->rect.cx(), layout.format.height - cover->rect.cy()}, cover->rect.w,
                                cover->rect.h, 6, usbsurf::usbStyle().coverDepth, 0});
        }
        // Port : l'ombre portée autour de l'ouverture est calculée avec une profondeur modeste, la
        // cavité réelle (14 mm) étant dessinée à part. Absent sur Android (pas de clé à insérer)
        const Element* port = layout.first(Kind::Port);
        const float portDepth = layout.sequence.portDepthMm * usbsurf::kUnitsPerMm;
        cdp3d::Opening portOpening{};
        std::vector<cdp3d::Opening> shaded = openings;
        if (port) {
            portOpening = {{port->rect.cx(), layout.format.height - port->rect.cy()}, port->rect.w,
                           port->rect.h, 2.5f, 10, 0};
            shaded.push_back(portOpening);
        }
        cdp3d::PainterStyle painted;
        painted.finish = style.finish;
        painted.textureDir = style.textureDir;
        const int occlusionSize = cdp3d::qualitySettings(quality).occlusionSize;
        const cdp3d::ImageData atlas =
            cdp3d::loadIconAtlas("usb", cdp3d::kUsbIconColumns, cdp3d::kUsbIconRows, error);
        if (atlas.width == 0) {
            return false;
        }
        if (!painter.create(quality, painted, atlas, cdp3d::kUsbIconColumns,
                            cdp3d::kUsbIconRows,
                            cdp3d::facadeOcclusion(occlusionSize, occlusionSize / 2, shaded), "",
                            error)) {
            return false;
        }
        // Le port traverse la plaque en relief et la façade ; la façade est percée sans parois, la
        // cavité entière étant une surface sombre à part
        {
            std::vector<cdp3d::Opening> pierced = openings;
            if (port) {
                cdp3d::Opening hole = portOpening;
                hole.depth = 0.01f;
                pierced.push_back(hole);
            }
            cdp3d::PlateMeshes withPort = cdp3d::piercedPlate(
                pierced, usbsurf::usbStyle().corner, 3, usbsurf::usbStyle().thickness, 5, segments, layout.format);
            face.upload(withPort.face);
            lips.upload(withPort.lips);
            const Element* plateElement = nullptr;
            for (const Element& e : layout.elements) {
                if (!port) {
                    break;
                }
                if (e.kind == Kind::Plate && e.rect.x <= port->rect.x && e.rect.y <= port->rect.y &&
                    e.rect.x + e.rect.w >= port->rect.x + port->rect.w &&
                    e.rect.y + e.rect.h >= port->rect.y + port->rect.h) {
                    plateElement = &e;
                }
            }
            if (plateElement) {
                cdp3d::Opening local = portOpening;
                local.center = {port->rect.cx() - plateElement->rect.cx(),
                                plateElement->rect.cy() - port->rect.cy()};
                topPlate.upload(cdp3d::extrudedPlateWithOpening(plateElement->rect.w, plateElement->rect.h,
                                                                8, 4, usbsurf::usbStyle().plateHeight, -1, local, segments));
                portPlateId = plateElement->id;
            }
            if (port) {
                portWalls.upload(cdp3d::openingWalls(portOpening, usbsurf::usbStyle().plateHeight, -portDepth, segments));
            }
        }
        buildKey(segments);
        if (layout.slider.rotary) {
            volumeKnob = cdp3d::knobMeshes(layout.slider.zone.w / 2, layout.slider.rotaryHeight,
                                           cdp3d::qualitySettings(quality).teeth, segments);
            volumeSkirt.upload(volumeKnob.skirt);
            volumeCap.upload(volumeKnob.cap);
        }
        cdp3d::MeshData heads;
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::Screw) {
                heads.append(cdp3d::screwHead({e.rect.cx(), layout.format.height - e.rect.cy()}, e.radius));
            }
        }
        if (!heads.indices.empty()) {
            screws.upload(heads);
        }
        const Rect& zone = layout.lcd.rich && layout.lcd.spectrum.w > 0 ? layout.lcd.spectrum : layout.lcd.bottomZone;
        spectrumBars.upload(cdp3d::equalizerMesh({lcd->rect.x + zone.x, lcd->rect.y + zone.y, zone.w, zone.h},
                                                 layout.lcd.columns, layout.lcd.rows, layout.format, true));
        ready = true;
        return true;
    }

    void destroy() {
        face.destroy();
        lips.destroy();
        screws.destroy();
        spectrumBars.destroy();
        volumeSkirt.destroy();
        volumeCap.destroy();
        body.destroy();
        topPlate.destroy();
        portWalls.destroy();
        keyBody.destroy();
        keyConnector.destroy();
        bodyDepth = 0;
        labels.clear();
        coverTexture.destroy();
        coverRevision = 0;
        coverImage = false;
        carouselArt.clear();
        blankCd.destroy();
        carouselOpen = false;
        painter.destroy();
        ready = false;
    }

    float press(const std::string& command, const UsbView& view) {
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
            const bool pierced = e.id == portPlateId && topPlate.vertexCount() > 0;
            painter.metal(pierced ? topPlate : painter.plate(e.rect.w, e.rect.h, 8, 4, usbsurf::usbStyle().plateHeight, -1),
                          glm::translate(glm::mat4(1), worldPoint({e.rect.cx(), e.rect.cy()}, 0)),
                          painter.surfaceColor(0.97f), true, 0.35f, 0.6f, 0, 0.9f);
        }
    }

    glm::vec3 litInk() const {
        const glm::vec3 accent = vec(layout.lcdColor);
        return style.finish == cdp3d::Finish::Black ? glm::mix(accent, glm::vec3(1), 0.35f)
                                                    : accent * 0.72f;
    }

    // Port USB-A : vraie cavité de 12,5 x 5,1 mm et 14 mm de profondeur (EF-ANI-02), la plaque
    // étant percée. Parois sombres, fond et languette portant quatre contacts dorés au fond
    void drawPort(const Element& e) {
        const float z = usbsurf::usbStyle().plateHeight + 0.15f;
        const Rect r = e.rect;
        const float depth = keyUnit(layout.sequence.portDepthMm);
        painter.shadow(r.inset(-8), z - 0.05f, 0.30f);
        const glm::vec4 lip = color4(196, 196, 202);
        painter.solid({r.x - 3, r.y - 3, r.w + 6, 3}, z, lip, 0.55f);           // lèvre métallique
        painter.solid({r.x - 3, r.y + r.h, r.w + 6, 3}, z, lip, 0.55f);
        painter.solid({r.x - 3, r.y, 3, r.h}, z, lip, 0.55f);
        painter.solid({r.x + r.w, r.y, 3, r.h}, z, lip, 0.55f);
        painter.matte(portWalls, glm::mat4(1), {0.085f, 0.085f, 0.095f});
        // Scène compacte : fond de la cavité peu profond, sinon la perspective (l'œil est loin du
        // port, près du centre de la pile) décale la languette dans l'ouverture
        const float visible = cdp3d::isCompactFormat(layout.format) ? std::min(depth, 5.0f) : depth;
        const float floor = -visible + 0.3f;
        painter.solid(r, floor, color4(5, 5, 7));
        const Rect inner = r.inset(3.0f);
        // Languette, plus claire que le fond, portant quatre contacts dorés
        const Rect tongue{inner.x + 5, inner.cy() - 3.5f, inner.w - 10, 9.5f};
        painter.solid(tongue, floor + 0.2f, color4(120, 120, 128));
        painter.solid({tongue.x, tongue.y + tongue.h - 1.4f, tongue.w, 1.4f}, floor + 0.25f, color4(40, 40, 46));
        const float step = tongue.w / 4;
        for (int i = 0; i < 4; ++i) {
            painter.solid({tongue.x + step * i + step * 0.18f, tongue.y + 1.6f, step * 0.64f, 4.2f},
                          floor + 0.3f, color4(214, 178, 84));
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
                intensity = std::fmod(now, 2 * usbsurf::usbStyle().blinkLedMs) < usbsurf::usbStyle().blinkLedMs ? 1.0f : 0.0f;
                break;
            }
            case cdpusb::LedState::Error:
                color = vec(layout.error);
                intensity = 1;
                break;
        }
        painter.led(e.center(), usbsurf::usbStyle().plateHeight + 0.6f, e.radius, color, view.power ? intensity : 0.0f);
    }

    // Texte en matrice de points sur la plaque : « CLE : MUSIQUE-NAS »
    void drawKeyName(const Element& e, const UsbView& view) {
        std::string value;
        if (view.power) {
            value = view.hasKey ? cdpusb::message("plaque.cle", {{"nom", usbsurf::lcdText(view.keyName)}})
                                : cdpusb::message("plaque.aucune_cle");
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
        painter.solid(back, usbsurf::usbStyle().plateHeight + 0.2f, color4(6, 6, 9), 1);
        painter.image(e.rect, usbsurf::usbStyle().plateHeight + 0.6f, out.texture, 1, true);
    }

    bool hasPlate() const { return layout.first(Kind::Plate) != nullptr; }

    static Align alignOf(const Element& e) {
        return e.align == 1 ? Align::Left : e.align == 2 ? Align::Right : Align::Center;
    }

    // Liste « À SUIVRE » (Android) : un creux discret, une ligne par piste (numéro, titre, durée)
    void drawQueue(const Element& e, const UsbView& view) {
        const float z = 0.5f;
        const Rect r = e.rect;
        painter.shadow(r.inset(-6), 0.12f, 0.22f);
        painter.solid(r, z, color4(0, 0, 0), view.power ? 0.10f : 0.06f);
        const float edge = 1.4f;
        for (const Rect& side : {Rect{r.x, r.y, r.w, edge}, Rect{r.x, r.y + r.h - edge, r.w, edge},
                                 Rect{r.x, r.y, edge, r.h}, Rect{r.x + r.w - edge, r.y, edge, r.h}}) {
            painter.solid(side, z + 0.1f, glm::vec4(look.ink, 1), 0.16f);
        }
        const int rows = std::max(1, e.rows);
        const float rowHeight = r.h / rows;
        const float size = std::min(e.size > 12 ? e.size : 18.0f, rowHeight * 0.5f);
        // Défilement : la première ligne affichée, bornée pour que la liste finisse sur la dernière piste
        const int total = static_cast<int>(view.upcoming.size());
        const int first = std::clamp(view.queueScroll, 0, std::max(0, total - rows));
        const bool scrolls = view.power && total > rows;
        const float gutter = scrolls ? 12.0f : 0.0f;       // la barre de défilement garde sa place
        for (int i = 0; i < rows; ++i) {
            const float y = r.y + rowHeight * i;
            if (i > 0) {
                painter.solid({r.x + 14, y, r.w - 28, 1.0f}, z + 0.1f, glm::vec4(look.ink, 1), 0.16f);
            }
            if (!view.power || first + i >= total) {
                continue;
            }
            const cdpusb::UpcomingView& item = view.upcoming[static_cast<size_t>(first + i)];
            const std::string id = "file-" + std::to_string(i);
            if (item.current) {
                // Piste en cours : texte noir gras, halo bleu (issue #27)
            }
            char number[16];
            std::snprintf(number, sizeof(number), "%02d", item.number);
            const float timeWidth = size * 3.6f;
            text(id + "-n", {r.x + 14, y, size * 2.4f, rowHeight}, z + 0.3f, number, size, 0.5f,
                 look.ink * 0.7f, Align::Left, 0.9f);
            // Police fixe : un titre trop long est tronqué par « … », jamais réduit
            text(id + "-t", {r.x + 14 + size * 3.0f, y, r.w - 28 - size * 3.0f - timeWidth - 6 - gutter, rowHeight},
                 z + 0.3f, item.title, size, 0.5f, item.current ? glm::vec3(0) : look.ink, Align::Left,
                 item.current ? 1.0f : 0.8f, true, item.current);
            if (item.duration > 0) {
                text(id + "-d", {r.x + r.w - 14 - gutter - timeWidth, y, timeWidth, rowHeight}, z + 0.3f,
                     cdpusb::formatClock(item.duration), size, 0.5f, look.ink * 0.7f, Align::Right, 0.9f);
            }
        }
        if (scrolls) {
            // Barre de défilement : glissière discrète et curseur proportionnel à la part visible
            const float trackX = r.x + r.w - 10.0f;
            const Rect track{trackX, r.y + 8.0f, 3.0f, r.h - 16.0f};
            painter.solid(track, z + 0.1f, glm::vec4(look.ink, 1), 0.12f);
            const float share = static_cast<float>(rows) / total;
            const float thumbH = std::max(14.0f, track.h * share);
            const float travel = track.h - thumbH;
            const float thumbY = track.y + travel * (static_cast<float>(first) / std::max(1, total - rows));
            painter.solid({trackX - 0.5f, thumbY, 4.0f, thumbH}, z + 0.2f, glm::vec4(look.ink, 1), 0.5f);
        }
    }

    void drawVolumeValue(const Element& e, const UsbView& view) {
        if (!view.power) {
            return;
        }
        text(e.id, e.rect, 0.6f, view.muted ? std::string("--") : std::to_string(view.volume), e.size,
             e.spacing, look.ink, alignOf(e), 1.0f);
    }

    void drawMarkings(const UsbView& view) {
        for (const Element& e : layout.elements) {
            const float z = hasPlate() ? usbsurf::usbStyle().plateHeight + 0.4f : 0.6f;
            if (e.kind == Kind::Engraving) {
                text(e.id, e.rect, z, e.text, e.size, e.spacing, look.ink, alignOf(e), 0.92f);
            } else if (e.kind == Kind::Queue) {
                drawQueue(e, view);
            } else if (e.kind == Kind::VolumeValue) {
                drawVolumeValue(e, view);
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
            const float falling = levels[i] - usbsurf::usbStyle().spectrumFall * static_cast<float>(elapsed / 1000.0);
            levels[i] = view.power ? std::max(target, falling) : 0.0f;
        }
    }

    void drawLcd(const UsbView& view) {
        const Element& e = *layout.first(Kind::Lcd);
        const Rect window = e.rect;
        const usbsurf::LcdLayout& lcd = layout.lcd;
        const LcdFrame frame = usbsurf::lcdFrame(view);
        const glm::vec3 colour = frame.error ? vec(layout.error) : vec(layout.lcdColor);
        const glm::vec3 background = colour * 0.028f + cdp3d::color3("fond_afficheur");
        const float floor = -usbsurf::usbStyle().lcdDepth;
        painter.solid(window.inset(-1), floor, glm::vec4(frame.lit ? background : glm::vec3(0.012f), 1));
        if (!frame.lit) {
            return;
        }
        const float z = floor + 0.6f;
        const float inner = window.w - 2 * lcd.margin;
        const bool hideState = frame.blinkState && std::fmod(now, 1000.0) >= 500.0;
        blinking = blinking || frame.blinkState;
        if (lcd.rich && frame.playing) {
            drawRichLcd(frame, view, window, z, colour, hideState);
            return;
        }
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

    // Lecture en cours sur l'afficheur riche (Android) : piste et format, la pochette à gauche, puis
    // artiste, titre, album et témoins, le spectre, la progression avec les temps
    void drawRichLcd(const LcdFrame& frame, const UsbView& view, const Rect& window, float z,
                     const glm::vec3& colour, bool hideState) {
        const usbsurf::LcdLayout& lcd = layout.lcd;
        const float inner = window.w - 2 * lcd.margin;
        const float textLeft = lcd.textLeft > 0 ? lcd.textLeft : lcd.margin;
        const float textWidth = window.w - textLeft - lcd.margin;
        // Le format prend sa largeur, la piste le reste
        const float formatWidth =
            std::min(inner * 0.6f, cdp3d::lcd::matrixWidth(usbsurf::lcdText(frame.stateRight), lcd.state.dot) + 4);
        line("lcd-etat", window, lcd.state.y, lcd.state.dot, lcd.margin, inner - formatWidth - 8,
             hideState ? std::string() : frame.trackLine, colour, z, Align::Left, nullptr, 0.9f);
        line("lcd-droite", window, lcd.state.y, lcd.state.dot, lcd.margin + inner - formatWidth,
             formatWidth, frame.stateRight, colour, z, Align::Right, nullptr, 0.8f);
        line("lcd-artiste", window, lcd.artist.y, lcd.artist.dot, textLeft, textWidth, frame.artist,
             colour, z, Align::Left, &artistScroll, 0.95f);
        line("lcd-titre", window, lcd.title.y, lcd.title.dot, textLeft, textWidth, frame.title, colour,
             z, Align::Left, &titleScroll, 0.9f);
        line("lcd-album", window, lcd.album.y, lcd.album.dot, textLeft, textWidth, frame.album, colour,
             z, Align::Left, &albumScroll, 0.7f);
        line("lcd-tags", window, lcd.tags.y, lcd.tags.dot, textLeft, textWidth, frame.tags, colour, z,
             Align::Left, nullptr, 0.6f);
        updateLevels(view);
        painter.equalizer(spectrumBars, glm::translate(glm::mat4(1), {0.0f, 0.0f, z}), levels,
                          lcd.columns, lcd.rows, colour);
        for (const float level : levels) {
            animating = animating || level > 0;
        }
        // Progression et temps
        const Rect bar{window.x + lcd.progress.x, window.y + lcd.progress.y, lcd.progress.w, lcd.progress.h};
        const Rect track{bar.x, bar.cy() - 3, bar.w, 6};
        painter.solid(track, z, glm::vec4(colour * 0.16f, 1));
        const float filled = track.w * std::clamp(frame.progress, 0.0f, 1.0f);
        if (filled >= 1) {
            painter.solid({track.x, track.y, filled, track.h}, z + 0.1f, glm::vec4(colour * 0.9f, 1));
        }
        const float timeWidth = lcd.progress.x - lcd.margin - 6;
        line("lcd-ecoule", window, lcd.progressY, lcd.bottom.dot, lcd.margin, timeWidth, frame.elapsed,
             colour, z, Align::Left, nullptr, 0.9f);
        line("lcd-reste", window, lcd.progressY, lcd.bottom.dot, lcd.progress.x + lcd.progress.w + 6,
             window.w - lcd.margin - (lcd.progress.x + lcd.progress.w + 6), frame.remaining, colour, z,
             Align::Right, nullptr, 0.9f);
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
        const bool rich = layout.lcd.rich;
        // Afficheur riche : la vignette n'existe que pendant la lecture, posée sur le fond de l'afficheur
        if (rich && !(view.power && usbsurf::lcdFrame(view).playing)) {
            return;
        }
        const float floor = rich ? -usbsurf::usbStyle().lcdDepth + 0.7f : -usbsurf::usbStyle().coverDepth;
        if (rich) {
            const glm::vec3 edge = vec(layout.lcdColor);
            painter.solid(window.inset(-1.5f), floor - 0.1f, glm::vec4(edge * 0.35f, 1));
            painter.solid(window, floor, color4(8, 11, 24));
        } else {
            painter.solid(window.inset(-1), floor, view.power ? color4(14, 14, 17) : color4(8, 8, 8));
        }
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
        const float fade = static_cast<float>(std::clamp((now - coverSince) / usbsurf::usbStyle().coverFadeMs, 0.0, 1.0));
        animating = animating || fade < 1;
        if (coverImage) {
            const float scale = std::min(window.w / coverWidth, window.h / coverHeight);
            const float w = coverWidth * scale;
            const float h = coverHeight * scale;
            painter.image({window.cx() - w / 2, window.cy() - h / 2, w, h}, floor + 0.8f,
                          coverTexture, fade);
            return;
        }
        // Sans pochette : logo USB gravé, et le nom de l'album s'il y en a un ; afficheur riche : la
        // légende « POCHETTE » sous le logo
        Label& logo = label("logo-usb");
        const glm::vec3 colour = vec(layout.lcdColor);
        const float logoHeight = rich ? window.h * 0.78f : window.h;
        if (logo.begin("logo" + std::to_string(rgba(colour).b) + (rich ? "r" : ""), window.w, logoHeight,
                       painter.pixelScale())) {
            drawUsbLogo(logo.surface, window.w, logoHeight, rgba(colour, 0.55f));
            logo.commit();
        }
        painter.image({window.x, window.y, window.w, logoHeight}, floor + 0.8f, logo.texture, 1);
        if (rich) {
            text("pochette-legende", {window.x, window.y + window.h * 0.74f, window.w, window.h * 0.2f},
                 floor + 1.0f, cdpusb::message("afficheur.pochette"), 12, 1.0f, glm::vec3(0.86f),
                 Align::Center, 0.95f);
        } else if (!view.album.empty() && view.hasKey) {
            text("pochette-album", {window.x + 14, window.y + window.h - 52, window.w - 28, 34},
                 floor + 1.0f, view.album, 19, 1.5f, glm::vec3(0.82f), Align::Center, 0.9f);
        }
    }

    // ---------------------------------------------------------- touches
    glm::vec3 keyTint() const { return painter.finishTint(0.95f * look.keyTone); }

    void drawKey(const Element& e, const UsbView& view) {
        const bool mode = e.kind == Kind::ModeKey;
        // Les touches de mode sont posées sur la plaque en relief (sans plaque, sur la façade)
        const bool onPlate = mode && hasPlate();
        const float base = onPlate ? usbsurf::usbStyle().plateHeight : 0.0f;
        const float amount = press(e.command, view);
        const float height = onPlate ? usbsurf::usbStyle().modeHeight : usbsurf::usbStyle().keyHeight;
        const float travel = mode ? usbsurf::usbStyle().travel * 0.5f : usbsurf::usbStyle().travel;
        const float sink = std::clamp(amount, -0.2f, 1.0f) * travel;
        if (e.radius > 0) {
            // Petit bouton rond (comme sur le lecteur de CD) : ombre ronde, la tache rectangulaire serait visible
            painter.halo(e.center(), base + 0.15f, e.radius + 8.0f, glm::vec3(0),
                         0.5f - 0.15f * std::clamp(amount, 0.0f, 1.0f));
        } else {
            painter.shadow(e.rect.inset(-9).inset(4 * std::max(amount, 0.0f)), base + 0.12f,
                           0.40f - 0.12f * std::clamp(amount, 0.0f, 1.0f));
        }
        const bool caption = !e.text.empty() && !mode;
        const bool wide = e.rect.w > e.rect.h * 1.6f && e.rect.h < 52;
        KeyPaint paint;
        paint.size = {e.rect.w, e.rect.h};
        paint.icon = e.icon.empty() ? -1
                     : cdp3d::usbIconIndex(e.command == "mute" && view.muted && view.power ? "speaker_off" : e.icon);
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
        const bool transport = cdp::isTransportCommand(e.command);
        const bool source = e.command.rfind("switch:", 0) == 0;
        paint.led = (view.power && !isPower && !mode && !transport && !source && e.command != "bluetooth") ? 1.0f : 0.0f;
        if (transport) {
            // Voyant piloté par l'état réel du lecteur, pas par la mise sous tension (§0.1)
            bool animated = false;
            paint.led = transportLeds.level(e.command, view.transport, view.power, now, &animated);
            blinking = blinking || animated;
        } else if (source) {
            // Sélecteur de source : seul l'appareil affiché est allumé (§0.3)
            paint.led = e.command == "switch:usb" && view.power ? 1.0f : 0.0f;
        }
        if (e.command == "mute") {
            paint.led = view.power && view.muted ? 1.0f : 0.0f;   // allumée seulement quand le son est coupé
        }
        if (e.command == "bluetooth") {
            paint.led = lit ? 1.0f : 0.0f;
        }
        if (isPower) {
            paint.led = view.power ? 1.0f : 0.0f;
            paint.ledOff = glm::mix(look.keyInk, paint.ledOn, 0.35f);   // seul voyant en veille
        }
        const float topZ = base + height - sink;
        const Rect r = e.rect;
        if (e.radius > 0) {
            // Petit bouton rond : anneau lumineux autour, le bouton recouvre le centre du halo
            painter.halo(e.center(), base + 0.2f, e.radius * 1.68f, litInk(),
                         0.35f + 0.65f * (e.command == "bluetooth" && lit ? 1.0f : 0.0f));
        }
        painter.key(painter.plate(r.w, r.h, e.radius > 0 ? e.radius : (mode ? 5.0f : 9.0f),
                                  mode ? 1.5f : 2.5f, height, -3),
                    glm::translate(glm::mat4(1), worldPoint({r.cx(), r.cy()}, base - sink)), paint);
        // Libellé : plein et lumineux quand la touche est active, atténué au repos (§0.2)
        const bool labelOn = (transport || source) ? paint.led > 0.5f : (view.power && !isPower);
        const bool backlit = labelOn;
        const glm::vec3 ink = backlit ? litInk() : look.keyInk;
        const float labelOpacity = cdp::labelAlpha(labelOn);
        const float textZ = topZ + 0.4f;
        if (caption && wide && paint.icon >= 0) {
            text(e.id + "-texte", {r.x + r.w * 0.48f, r.y, r.w * 0.46f, r.h}, textZ, e.text, 12.5f, 2,
                 ink, Align::Left, labelOpacity);
        } else if (caption && paint.icon < 0) {
            text(e.id + "-texte", r, textZ, e.text, 13, 1.5f, ink, Align::Center, labelOpacity);   // touche sans icône
        }
        if (mode) {
            const bool on = (e.command == "switch:usb" || e.command == "source") ? view.power
                                                                                    : view.button(e.command).on;
            painter.led({r.x + 12, r.cy()}, textZ - 0.2f, 3.0f, litInk() * 1.2f, on ? 1.0f : 0.0f);
            // Libellé des touches de mode et de source : lumineux seulement si la touche est allumée
            text(e.id + "-texte", {r.x + 20, r.y, r.w - 24, r.h}, textZ, e.text, e.size, 1.4f,
                 on ? litInk() : look.keyInk, Align::Center, cdp::labelAlpha(on));
        }
    }

    // Bouton rotatif de volume, même aspect que celui du tuner : 270 degrés de course, repère
    // tourné avec le capuchon ; le glisser vertical du curseur le fait tourner
    void drawVolumeKnob(const UsbView& view) {
        const usbsurf::SliderLayout& s = layout.slider;
        const float degrees = -135.0f + 2.7f * static_cast<float>(view.volume);
        painter.shadow(s.zone.inset(-14), 0.10f, 0.50f);
        const glm::mat4 at = glm::translate(glm::mat4(1), worldPoint({s.zone.cx(), s.zone.cy()}, 0.2f));
        const glm::mat4 turned = glm::rotate(at, glm::radians(-degrees), {0.0f, 0.0f, 1.0f});
        painter.metal(volumeSkirt, turned, painter.surfaceColor(0.78f * look.keyTone), true, 0.28f,
                      0.3f, 0, 0.2f);
        painter.metal(volumeCap, at, painter.finishTint(1.0f * look.keyTone), false, 0.24f, 0.8f, 0,
                      0.35f, true);
        const float from = volumeKnob.capRadius * 0.45f;
        const float to = volumeKnob.capRadius * 0.86f;
        const float width = std::max(2.4f, s.zone.w / 2 * 0.07f);
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1), worldPoint({s.zone.cx(), s.zone.cy()},
                                                                         volumeKnob.capTop + 0.6f)),
                                  glm::radians(-degrees), {0.0f, 0.0f, 1.0f});
        m = glm::translate(m, {0.0f, (from + to) / 2, 0.0f});
        painter.quadMesh(glm::scale(m, {width, to - from, 1.0f}),
                         glm::vec4(vecColor(look.ink)), view.power ? 1.0f : 0.5f);
    }

    // Curseur de volume : rainure en creux, poignée en relief, touche muet (§9.7)
    void drawSlider(const UsbView& view) {
        const usbsurf::SliderLayout& s = layout.slider;
        if (!s.present()) {
            return;
        }
        if (s.rotary) {
            drawVolumeKnob(view);
            return;
        }
        // Rainure et sa partie « pleine »
        painter.shadow(s.groove.inset(-6), 0.10f, 0.35f);
        painter.solid(s.groove.inset(-1.5f), 0.25f, color4(12, 12, 15));
        painter.solid(s.groove, 0.35f, color4(30, 30, 35));
        const bool horizontal = s.horizontal();
        const float knobY = usbsurf::sliderKnobCenterY(s, view.volume);
        const float knobX = usbsurf::sliderKnobCenterX(s, view.volume);
        if (view.power) {
            const glm::vec4 fill(litInk() * (view.muted ? 0.35f : 0.9f), 1);
            if (horizontal) {
                painter.solid({s.groove.x + 1, s.groove.y + 1, knobX - s.groove.x - 1, s.groove.h - 2}, 0.45f, fill);
            } else {
                painter.solid({s.groove.x + 1, knobY, s.groove.w - 2, s.groove.y + s.groove.h - knobY}, 0.45f, fill);
            }
        }
        // Poignée : métal brossé, repère central
        const float grip = press("slider", view);
        const Rect knob = horizontal ? Rect{knobX - s.knobWidth / 2, s.groove.cy() - s.knobHeight / 2,
                                            s.knobWidth, s.knobHeight}
                                     : Rect{s.groove.cx() - s.knobWidth / 2, knobY - s.knobHeight / 2,
                                            s.knobWidth, s.knobHeight};
        painter.shadow(knob.inset(-6), 0.12f, 0.45f);
        painter.metal(painter.plate(knob.w, knob.h, horizontal ? std::min(knob.w, knob.h) / 2 : 5, 2,
                                    9.0f - 1.5f * grip, -2),
                      glm::translate(glm::mat4(1), worldPoint({knob.cx(), knob.cy()}, 0)),
                      painter.finishTint(0.98f * look.keyTone), false, 0.28f, 0.5f, 0, 0.5f, false);
        if (!horizontal) {
            painter.solid({knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f, vecColor(look.ink), 0.8f);
        }
        // Touche muet
        if (!s.hasMute()) {
            return;
        }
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

    // ---------------------------------------------------------- carrousel (issue #25)
    // Par-dessus la façade : fond sombre, pochettes en perspective et leurs reflets, flèches.
    // Une pochette pas encore connue est le CD vierge, avec l'artiste et l'album écrits dessus
    struct CarouselArt {
        cdp3d::Texture texture;
        uint64_t revision{0};
        double since{-1e9};
    };
    std::map<std::string, std::unique_ptr<CarouselArt>> carouselArt;
    cdp3d::Texture blankCd;
    bool carouselOpen{false};
    int carouselTarget{0};
    double carouselFrom{0};
    double carouselShown{0};
    double carouselAt{-1e9};

    // Pose, glissement et couleurs : appareils/usb/scene.json
    static const usbsurf::UsbCarouselStyle& carouselStyle() { return usbsurf::usbStyle().carousel; }
    static glm::vec3 rgb3(const uint8_t (&c)[3]) { return glm::vec3(c[0], c[1], c[2]) / 255.0f; }
    static Rgba packRgba(const uint8_t (&c)[3], float alpha = 1) {
        return Rgba{c[0], c[1], c[2], static_cast<uint8_t>(alpha * 255 + 0.5f)};
    }

    void carouselText(Label& out, const cdpusb::CarouselItemView& item, float side) {
        if (!out.begin(item.artist + '\n' + item.album, side, side, painter.pixelScale())) {
            return;
        }
        cdp3d::TrueTypeFont& font = painter.font();
        const float size = side * 0.062f;
        const float width = side * cdpusb::kBlankCdTextWidth;
        const size_t maxChars = static_cast<size_t>(std::max(6.0f, width / (size * 0.58f)));
        const Rgba ink{cdpusb::kBlankCdInk[0], cdpusb::kBlankCdInk[1], cdpusb::kBlankCdInk[2], 255};
        const auto block = [&](const std::string& value, float centerY, float scale) {
            const std::vector<std::string> lines = usbsurf::carouselTextLines(value, maxChars);
            const float lineSize = size * scale;
            const float step = lineSize * 1.35f;
            float y = centerY - step * (static_cast<float>(lines.size()) - 1) / 2;
            for (const std::string& line : lines) {
                float fit = lineSize;
                float w = font.textWidth(line, fit, 0.5f);
                if (w > width) {
                    fit *= width / w;
                    w = font.textWidth(line, fit, 0.5f);
                }
                font.draw(out.surface, line, (side - w) / 2, y, fit, ink, 0.5f);
                y += step;
            }
        };
        block(item.artist, side * cdpusb::kBlankCdArtistY, 1.0f);
        block(item.album, side * cdpusb::kBlankCdAlbumY, 0.9f);
        out.commit();
    }

    // Petite icône de lecture posée sur la pochette centrale : disque sombre, triangle clair
    Label& carouselPlayIcon(float size) {
        Label& out = label("carousel-lecture");
        if (out.begin("lecture", size, size, painter.pixelScale())) {
            const usbsurf::UsbCarouselStyle& style = carouselStyle();
            out.surface.fillRect(0, 0, size, size, packRgba(style.playBack, style.playBackOpacity), size / 2);
            const Rgba ink = packRgba(style.play);
            // Triangle tracé en traits verticaux, de la base à la pointe
            const float left = size * 0.38f, right = size * 0.72f, half = size * 0.2f;
            for (float x = left; x <= right; x += 0.5f) {
                const float h = half * (right - x) / (right - left);
                out.surface.line(x, size / 2 - h, x, size / 2 + h, 1.0f, ink);
            }
            out.commit();
        }
        return out;
    }

    // Bouton rond « ‹ » ou « › »
    void carouselButton(const std::string& id, const Rect& r, bool left, bool enabled) {
        Label& out = label(id);
        if (out.begin(std::string(left ? "<" : ">") + (enabled ? "1" : "0"), r.w, r.h, painter.pixelScale())) {
            const usbsurf::UsbCarouselStyle& style = carouselStyle();
            out.surface.fillRect(0, 0, r.w, r.h, packRgba(style.button, style.buttonOpacity), r.w / 2);
            const Rgba ink = packRgba(enabled ? style.arrow : style.arrowOff);
            const float cx = r.w / 2, cy = r.h / 2, d = r.w * 0.14f;
            const float tip = left ? cx - d : cx + d, back = left ? cx + d * 0.7f : cx - d * 0.7f;
            out.surface.line(back, cy - d * 1.5f, tip, cy, r.w * 0.07f, ink);
            out.surface.line(tip, cy, back, cy + d * 1.5f, r.w * 0.07f, ink);
            out.commit();
        }
        painter.image(r, carouselStyle().depth + 60, out.texture, 1);
    }

    // `area` : la zone visible de la fenêtre, en coordonnées de scène ; le carrousel la remplit
    void drawCarousel(const UsbView& view, const Rect& area) {
        const cdpusb::CarouselView& c = view.carousel;
        if (!view.power || view.screen != cdpusb::Screen::Carousel) {
            carouselOpen = false;
            return;
        }
        if (!carouselOpen) {
            carouselOpen = true;
            carouselTarget = c.position;
            carouselFrom = carouselShown = c.position;
            carouselAt = -1e9;
        }
        if (c.position != carouselTarget) {
            carouselFrom = carouselShown;
            carouselTarget = c.position;
            carouselAt = now;
        }
        const usbsurf::UsbCarouselStyle& style = carouselStyle();
        const double t = style.slideMs > 0 ? std::clamp((now - carouselAt) / style.slideMs, 0.0, 1.0) : 1.0;
        carouselShown = carouselFrom + (carouselTarget - carouselFrom) * (t * t * (3 - 2 * t));
        animating = animating || t < 1;
        if (!blankCd.valid()) {
            const auto image = cdpusb::blankCdImage();
            blankCd.upload(image->width, image->height, image->rgba.data(), cdp3d::Wrap::Clamp, true);
        }
        const usbsurf::CarouselGeometry g = usbsurf::carouselGeometry(area);
        // Fond en dégradé, du haut vers le bas. Plus loin de la caméra que le plan des pochettes,
        // il est agrandi pour couvrir toute la fenêtre
        const float spread = (style.cameraDistance + style.depth - style.panelDepth) / style.cameraDistance * 1.05f;
        const Rect back{g.panel.cx() - g.panel.w * spread / 2, g.panel.cy() - g.panel.h * spread / 2,
                        g.panel.w * spread, g.panel.h * spread};
        constexpr int kBands = 16;
        for (int i = 0; i < kBands; ++i) {
            const float f = std::pow(static_cast<float>(i) / (kBands - 1), 1.6f);
            const Rect band{back.x, back.y + back.h * i / kBands, back.w, back.h / kBands + 1};
            painter.solid(band, style.panelDepth,
                          glm::vec4(glm::mix(rgb3(style.backTop), rgb3(style.backBottom), f), 1));
        }
        // Pochettes, de la plus éloignée à la centrale
        struct Placed {
            const cdpusb::CarouselItemView* item;
            float offset;
        };
        std::vector<Placed> placed;
        std::map<std::string, bool> visible;
        for (const cdpusb::CarouselItemView& item : c.items) {
            const float offset = static_cast<float>(c.position + item.offset - carouselShown);
            visible[item.albumKey] = true;
            if (std::abs(offset) <= usbsurf::kCarouselSide + 0.5f) {
                placed.push_back({&item, offset});
            }
        }
        std::sort(placed.begin(), placed.end(),
                  [](const Placed& a, const Placed& b) { return std::abs(a.offset) > std::abs(b.offset); });
        for (const Placed& p : placed) {
            const cdpusb::CarouselItemView& item = *p.item;
            const usbsurf::CarouselPose pose = usbsurf::carouselPose(g, p.offset);
            const float near = std::min(std::abs(p.offset), 1.0f);
            const float z = style.depth + 30.0f * (1.0f - near) - 10.0f * std::abs(p.offset);
            const glm::vec3 pivot = worldPoint(pose.center, z);
            const glm::mat4 turn = glm::translate(
                glm::rotate(glm::translate(glm::mat4(1), pivot), glm::radians(pose.angleDeg), {0, 1, 0}), -pivot);
            const Rect rect{pose.center.x - pose.side / 2, pose.center.y - pose.side / 2, pose.side, pose.side};
            // Image : la pochette si elle est arrivée (fondu de 300 ms), sinon le CD vierge
            CarouselArt* art = nullptr;
            if (item.art && item.art->width > 0) {
                std::unique_ptr<CarouselArt>& slot = carouselArt[item.albumKey];
                if (!slot) {
                    slot = std::make_unique<CarouselArt>();
                }
                if (slot->revision != item.artRevision) {
                    slot->texture.upload(item.art->width, item.art->height, item.art->rgba.data(),
                                         cdp3d::Wrap::Clamp, true);
                    slot->revision = item.artRevision;
                    slot->since = now;
                }
                art = slot.get();
            }
            const float fade = art ? static_cast<float>(std::clamp((now - art->since) / usbsurf::usbStyle().coverFadeMs,
                                                                     0.0, 1.0))
                                   : 0.0f;
            animating = animating || (art && fade < 1);
            const glm::vec4 tint(pose.shade, pose.shade, pose.shade, 1);
            // Reflet sur le sol : l'image retournée sous son bord bas, très atténuée
            const float bottom = worldPoint({0, pose.center.y + pose.side / 2}, z).y;
            const glm::mat4 mirror = glm::translate(
                glm::scale(glm::translate(glm::mat4(1), {0, bottom, 0}), {1, -1, 1}), {0, -bottom, 0});
            Label& text = label("carousel-texte-" + item.albumKey);
            if (fade < 1) {
                carouselText(text, item, g.side);
                painter.image(rect, z, blankCd, style.reflection, false, mirror * turn, tint);
                painter.image(rect, z, blankCd, 1, false, turn, tint);
                painter.image(rect, z + 0.5f, text.texture, 1, false, turn, tint);
            }
            if (art) {
                painter.image(rect, z, art->texture, style.reflection * fade, false, mirror * turn, tint);
                painter.image(rect, z + 1.0f, art->texture, fade, false, turn, tint);
            }
            // Sur la pochette centrale, en bas à droite : l'icône de lecture
            const float shown = std::clamp(1.0f - std::abs(p.offset) * 3.0f, 0.0f, 1.0f);
            if (shown > 0) {
                const float size = pose.side * 0.15f;
                const Label& play = carouselPlayIcon(size);
                const Rect at{rect.x + rect.w - size * 1.35f, rect.y + rect.h - size * 1.35f, size, size};
                painter.image(at, z + 2.0f, play.texture, shown, false, turn, tint);
            }
        }
        // Ce qui n'est plus visible libère sa texture
        for (auto it = carouselArt.begin(); it != carouselArt.end();) {
            it = visible.count(it->first) ? std::next(it) : carouselArt.erase(it);
        }
        for (auto it = labels.begin(); it != labels.end();) {
            const bool carouselLabel = it->first.rfind("carousel-texte-", 0) == 0;
            it = carouselLabel && !visible.count(it->first.substr(15)) ? labels.erase(it) : std::next(it);
        }
        carouselButton("carousel-precedent", g.previous, true, c.position > 0);
        carouselButton("carousel-suivant", g.next, false, c.position + 1 < c.count);
        // Sous les pochettes : l'album central et sa place dans la liste
        for (const cdpusb::CarouselItemView& item : c.items) {
            if (item.offset == 0) {
                const float y = g.floorY + g.side * 0.16f;
                text("carousel-legende", {g.panel.x + g.panel.w * 0.15f, y, g.panel.w * 0.7f, 30}, style.depth + 50,
                     item.artist + " - " + item.album, 20, 0.5f, rgb3(style.caption), Align::Center, 1,
                     true);
                text("carousel-place", {g.panel.x + g.panel.w * 0.35f, y + 30, g.panel.w * 0.3f, 22}, style.depth + 50,
                     std::to_string(c.position + 1) + " / " + std::to_string(c.count), 14, 1,
                     rgb3(style.place));
            }
        }
    }

    void draw(const UsbView& view, const glm::vec3& eye) {
        painter.setDim(0);
        drawPlate();
        drawLcd(view);
        painter.glass(layout.first(Kind::Lcd)->rect, 0.4f, eye);
        drawCover(view);
        if (!layout.lcd.rich) {
            painter.glass(layout.first(Kind::Cover)->rect, 0.4f, eye);
        }
        drawMarkings(view);
        drawControls(view);
        drawInsertedKey();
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

void UsbRenderer::setKey(const usbsurf::KeyPose& pose, const std::string& name) {
    // La clé USB n'est plus dessinée : ni au repos ni pendant son animation
    impl_->keyPose = pose;
    impl_->keyPose.visible = false;
    impl_->keyPose.ledOn = false;
    impl_->keyName = name;
}

std::vector<glm::vec3> UsbRenderer::keyPoints() const {
    const usbsurf::KeySequenceConfig& k = impl_->layout.sequence;
    const usbsurf::Element* portElement = impl_->layout.first(usbsurf::Kind::Port);
    if (!portElement) {
        return {};
    }
    const usbsurf::Element& port = *portElement;
    const float halfWidth = impl_->keyUnit(k.bodyWidthMm) / 2;
    const float halfThickness = impl_->keyUnit(k.bodyThicknessMm) / 2;
    // L'approche à 5 mm du port ; la clé qui apparaît plus loin, en fondu, peut déborder du cadre
    const float near = impl_->keyUnit(k.approachDistanceMm);
    const float far = near + impl_->keyUnit(k.connectorLengthMm + k.bodyLengthMm);
    std::vector<glm::vec3> points;
    for (const float x : {-halfWidth, halfWidth}) {
        for (const float y : {-halfThickness, halfThickness}) {
            for (const float z : {near, far}) {
                points.push_back({port.rect.cx() + x, impl_->layout.format.height - port.rect.cy() + y, z});
            }
        }
    }
    return points;
}

bool UsbRenderer::finishMapped() const { return impl_->painter.mapped(); }

void UsbRenderer::draw(const UsbView& view, const glm::mat4& viewProjection, const glm::vec3& eye,
                       const glm::mat4& rotation, float pixelScale, double nowMs) {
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

void UsbRenderer::render(const UsbView& view, const cdp3d::Camera& camera,
                         const cdp3d::Viewport& viewport, double nowMs) {
    using cdp3d::gl;
    gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const int width = static_cast<int>(std::lround(impl_->layout.format.width * viewport.scale));
    const int height = static_cast<int>(std::lround(impl_->layout.format.height * viewport.scale));
    const int left = static_cast<int>(std::lround(viewport.offsetX));
    const int bottom = viewport.windowHeight - height - static_cast<int>(std::lround(viewport.offsetY));
    gl.Viewport(left, bottom, width, height);
    impl_->painter.stats() = {};
    draw(view, camera.viewProjection(), camera.eye(), glm::mat4(1), std::max(0.5f, viewport.scale),
         nowMs);
}

void UsbRenderer::drawOverlay(const UsbView& view, const usbsurf::Rect& area, int windowWidth,
                              int windowHeight, double nowMs) {
    using cdp3d::gl;
    Impl& d = *impl_;
    if (!d.ready) {
        return;
    }
    if (!view.power || view.screen != cdpusb::Screen::Carousel) {
        d.carouselOpen = false;
        return;
    }
    if (area.w <= 0 || area.h <= 0 || windowWidth <= 0 || windowHeight <= 0) {
        return;
    }
    const cdp3d::FormatScope formatScope(d.layout.format);
    d.now = nowMs;
    // Caméra virtuelle de face : le plan des pochettes remplit exactement la zone visible, donc un
    // point de la fenêtre est aussi un point de la scène (les contacts n'ont pas de projection)
    const usbsurf::UsbCarouselStyle& style = usbsurf::usbStyle().carousel;
    const float distance = style.cameraDistance;
    const glm::vec3 look = worldPoint({area.cx(), area.cy()}, 0.0f);
    glm::vec3 eye = look;
    eye.z += style.depth + distance;
    const glm::mat4 projection = glm::perspective(2.0f * std::atan(area.h / 2.0f / distance), area.w / area.h,
                                                  distance * 0.05f, (distance + style.depth) * 3.0f);
    gl.Viewport(0, 0, windowWidth, windowHeight);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_DEPTH_BUFFER_BIT);
    d.painter.begin(projection * glm::lookAt(eye, look, {0.0f, 1.0f, 0.0f}), eye, glm::mat4(1), 0,
                    std::max(0.5f, static_cast<float>(windowHeight) / area.h));
    d.drawCarousel(view, area);
}

void UsbRenderer::drawBody(const glm::mat4& viewProjection, const glm::vec3& eye,
                           const glm::mat4& rotation, float depth, Rgb color, float roughness) {
    if (!impl_->ready) {
        return;
    }
    const cdp3d::FormatScope formatScope(impl_->layout.format);
    if (impl_->bodyDepth != depth) {
        impl_->bodyDepth = depth;
        impl_->body.upload(cdp3d::buildPlayerBody(
            usbsurf::usbStyle().corner, usbsurf::usbStyle().thickness, depth, cdp3d::qualitySettings(impl_->painter.quality()).cornerSegments,
            impl_->layout.format));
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
