#include "theme_overlay.h"

#include "embedded.h"
#include "plugins/common/ui_pack/messages.h"
#include "ui_assets.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace cdp3d {

namespace {

constexpr float kMargin = 14.0f;
constexpr float kBadgePortrait = 24.0f;    // côté de la pastille (portrait)
constexpr float kBadgeLandscape = 16.0f;   // côté de la pastille (paysage)

Rgba rgba(glm::vec3 color, float alpha = 1.0f) {
    const auto channel = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return {channel(color.r), channel(color.g), channel(color.b), channel(alpha)};
}

glm::vec3 vec(Rgb c) { return {c.r, c.g, c.b}; }

} // namespace

// ------------------------------------------------------------------ géométrie
Rect ThemeOverlay::badgeRect(SceneFormat format) {
    // Les façades laissent libre un liseré au bord de la scène (22 unités en bas en portrait, 16
    // à droite en paysage) : la pastille s'y loge, loin du bouton marche/arrêt
    if (format.height > format.width) {
        return {format.width - kBadgePortrait - 4.0f, format.height - kBadgePortrait - 1.0f, kBadgePortrait,
                kBadgePortrait};
    }
    return {format.width - kBadgeLandscape, format.height / 2 - kBadgeLandscape / 2, kBadgeLandscape,
            kBadgeLandscape};
}

bool ThemeOverlay::badgeHit(SceneFormat format, Point at) {
    const Rect r = badgeRect(format);
    return r.inset(-4.0f).contains(at);   // zone de toucher un peu plus large que le dessin
}

ThemeOverlay::Layout ThemeOverlay::layoutFor(SceneFormat format, size_t themeCount) {
    Layout l;
    const bool portrait = format.height > format.width;
    const float width = std::min(format.width - 32.0f, portrait ? 560.0f : 760.0f);
    const float rowHeight = format.height < 520.0f ? 56.0f : 78.0f;
    const float head = 34.0f + 26.0f + 3 * kMargin;
    const float height = std::min(format.height - 16.0f,
                                  head + static_cast<float>(themeCount) * (rowHeight + 8.0f) + 48.0f + kMargin);
    l.panel = {(format.width - width) / 2, (format.height - height) / 2, width, height};
    const Rect inner = l.panel.inset(kMargin);
    l.title = {inner.x, inner.y, inner.w, 34.0f};
    l.section = {inner.x, l.title.y + l.title.h + 6.0f, inner.w, 26.0f};
    const float closeHeight = 40.0f;
    l.close = {inner.x + inner.w - 190.0f, inner.y + inner.h - closeHeight, 190.0f, closeHeight};
    float y = l.section.y + l.section.h + 8.0f;
    const float room = l.close.y - 8.0f - y;
    const float each = std::min(rowHeight, themeCount ? (room - 8.0f * static_cast<float>(themeCount - 1)) /
                                                         static_cast<float>(themeCount)
                                                      : rowHeight);
    for (size_t i = 0; i < themeCount; ++i) {
        l.rows.push_back({inner.x, y, inner.w, each});
        y += each + 8.0f;
    }
    return l;
}

int ThemeOverlay::rowAt(const Layout& layout, Point at) {
    for (size_t i = 0; i < layout.rows.size(); ++i) {
        if (layout.rows[i].contains(at)) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// ------------------------------------------------------------------ vie
bool ThemeOverlay::create(std::string& error) {
    destroy();
    if (!loadPackFont("fenetre", fontData_, error) || !font_.load(fontData_.data())) {
        if (error.empty()) {
            error = "commun/polices.json : police « fenetre » illisible";
        }
        return false;
    }
    program_created_ = true;
    if (!program_.create(embedded::textured_vert, embedded::textured_frag, "", error)) {
        return false;
    }
    const uint8_t whitePixel[4] = {255, 255, 255, 255};
    white_.upload(1, 1, whitePixel, Wrap::Clamp, false);
    quad_.upload(quad(1, 1));
    ready_ = true;
    return true;
}

void ThemeOverlay::destroy() {
    open_ = false;
    if (!ready_ && !program_created_) {
        return;   // jamais créé : aucune ressource graphique à libérer
    }
    program_created_ = false;
    ready_ = false;
    quad_.destroy();
    white_.destroy();
    label_.texture.destroy();
    label_.key.clear();
    badge_.texture.destroy();
    badge_.key.clear();
    program_.destroy();
}

void ThemeOverlay::open() {
    open_ = true;
    pressedRow_ = -1;
    pressedClose_ = false;
    label_.key.clear();
}

void ThemeOverlay::close() {
    open_ = false;
    pressedRow_ = -1;
    pressedClose_ = false;
}

// ------------------------------------------------------------------ contacts
bool ThemeOverlay::pointerDown(Point at) {
    if (!open_) {
        return false;
    }
    layout_ = layoutFor(format_, themes().size());
    if (!layout_.panel.contains(at)) {
        close();   // un contact hors de la fenêtre la referme
        return true;
    }
    pressedClose_ = layout_.close.contains(at);
    pressedRow_ = pressedClose_ ? -1 : rowAt(layout_, at);
    return true;
}

bool ThemeOverlay::pointerMove(Point at) {
    if (!open_) {
        return false;
    }
    // Le doigt qui quitte la touche l'annule (comme les boutons des appareils)
    if (pressedRow_ >= 0 && rowAt(layout_, at) != pressedRow_) {
        pressedRow_ = -1;
    }
    if (pressedClose_ && !layout_.close.contains(at)) {
        pressedClose_ = false;
    }
    return true;
}

bool ThemeOverlay::pointerUp(Point at) {
    if (!open_) {
        return false;
    }
    const int row = pressedRow_;
    const bool closing = pressedClose_;
    pressedRow_ = -1;
    pressedClose_ = false;
    if (closing && layout_.close.contains(at)) {
        close();
    } else if (row >= 0 && rowAt(layout_, at) == row && onSelect) {
        onSelect(themes()[static_cast<size_t>(row)].id);
    }
    return true;
}

void ThemeOverlay::pointerCancel() {
    pressedRow_ = -1;
    pressedClose_ = false;
}

bool ThemeOverlay::key(const std::string&) {
    if (!open_) {
        return false;
    }
    close();
    return true;
}

// ------------------------------------------------------------------ dessin
void ThemeOverlay::paint(Surface& surface, const Layout& layout) {
    const Theme& active = activeTheme();
    const glm::vec3 ink = vec(active.preview[2]) * 0.5f + glm::vec3(0.35f);
    const float ox = layout.panel.x;
    const float oy = layout.panel.y;
    const auto at = [&](const Rect& r) { return Rect{r.x - ox, r.y - oy, r.w, r.h}; };
    const float pw = layout.panel.w;
    const float ph = layout.panel.h;

    // Fond sombre cerné d'un filet aux couleurs du thème actif
    surface.fillRect(0, 0, pw, ph, rgba(glm::vec3(0.16f)), 13);
    surface.fillRect(2, 2, pw - 4, ph - 4, rgba(glm::vec3(0.05f), 0.97f), 11);
    surface.fillRect(10, 2, pw - 20, 2, rgba(ink, 0.7f));

    const Rect title = at(layout.title);
    font_.draw(surface, cdpack::text("parametres.titre"), title.x + 6, title.cy(), 24.0f, rgba(glm::vec3(1)), 2.5f);
    const Rect section = at(layout.section);
    surface.fillRect(section.x, section.y, section.w, section.h, rgba(ink, 0.14f), 5);
    font_.draw(surface, cdpack::text("parametres.design"), section.x + 10, section.cy(), 15.0f,
               rgba(ink), 2.0f);

    const std::vector<Theme>& all = themes();
    for (size_t i = 0; i < all.size() && i < layout.rows.size(); ++i) {
        const Theme& theme = all[i];
        const Rect row = at(layout.rows[i]);
        const bool isActive = theme.id == active.id;
        const bool down = pressedRow_ == static_cast<int>(i);
        surface.fillRect(row.x, row.y, row.w, row.h,
                         rgba(isActive ? ink : glm::vec3(0.6f), down ? 0.35f : isActive ? 0.2f : 0.1f), 8);
        if (isActive) {
            surface.fillRect(row.x, row.y, 4, row.h, rgba(ink), 2);
        }
        // Aperçu : façade, avec un voyant et une inscription aux couleurs du thème
        const float pad = 8.0f;
        const Rect swatch{row.x + pad + 4, row.y + pad, std::min(row.w * 0.22f, 130.0f), row.h - 2 * pad};
        surface.fillRect(swatch.x, swatch.y, swatch.w, swatch.h, rgba(vec(theme.preview[0])), 6);
        surface.fillRect(swatch.x, swatch.y, swatch.w, 2, rgba(glm::vec3(1), 0.35f), 0);
        surface.fillRect(swatch.x + 8, swatch.y + swatch.h * 0.28f, swatch.w * 0.55f, 4,
                         rgba(vec(theme.preview[2])), 2);
        surface.fillRect(swatch.x + 8, swatch.y + swatch.h * 0.28f + 12, swatch.w * 0.35f, 4,
                         rgba(vec(theme.preview[2]), 0.6f), 2);
        const float led = std::min(swatch.h * 0.26f, 16.0f);
        surface.fillRect(swatch.x + swatch.w - led - 10, swatch.y + swatch.h - led - 8, led, led,
                         rgba(vec(theme.preview[1])), led / 2);
        const float size = std::min(24.0f, row.h * 0.36f);
        font_.draw(surface, cdpack::text(theme.nameKey), swatch.x + swatch.w + 16, row.cy(), size,
                   rgba(glm::vec3(1)), 1.5f);
        if (isActive) {
            const std::string tag = cdpack::text("parametres.theme.actif");
            const float tagSize = 13.0f;
            const float w = font_.textWidth(tag, tagSize, 1.5f);
            font_.draw(surface, tag, row.x + row.w - w - 14, row.cy(), tagSize, rgba(ink), 1.5f);
        }
    }

    const Rect close = at(layout.close);
    surface.fillRect(close.x, close.y, close.w, close.h, rgba(ink, pressedClose_ ? 0.55f : 0.16f), 6);
    surface.fillRect(close.x, close.y, close.w, 1.5f, rgba(ink, 0.5f), 0);
    const std::string label = cdpack::text("parametres.fermer");
    const float size = 18.0f;
    const float w = font_.textWidth(label, size, 1.5f);
    font_.draw(surface, label, close.x + (close.w - w) / 2, close.cy(), size, rgba(glm::vec3(1)), 1.5f);
}

void ThemeOverlay::drawQuad(const Viewport& viewport, SceneFormat format, const Rect& r,
                            const Texture& texture, glm::vec4 tint, float opacity) {
    const float winW = static_cast<float>(viewport.windowWidth);
    const float winH = static_cast<float>(viewport.windowHeight);
    const float a = 2.0f * viewport.scale / winW;
    const float b = 2.0f * viewport.offsetX / winW - 1.0f;
    const float c = 2.0f * viewport.scale / winH;
    const float d = 1.0f - 2.0f * (viewport.offsetY + format.height * viewport.scale) / winH;
    const glm::mat4 projection(a, 0, 0, 0, 0, c, 0, 0, 0, 0, 1, 0, b, d, 0, 1);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (const GLuint attribute : {kAttribPosition, kAttribNormal, kAttribUv}) {
        gl.EnableVertexAttribArray(attribute);
    }
    program_.use();
    program_.set("uViewProj", projection);
    program_.set("uTexture", 0);
    program_.set("uDim", 0.0f);
    FrameStats stats;
    const glm::mat4 model = glm::scale(
        glm::translate(glm::mat4(1), glm::vec3(r.cx(), format.height - r.cy(), 0.0f)),
        glm::vec3(r.w, r.h, 1.0f));
    program_.set("uModel", model);
    program_.set("uTint", tint);
    program_.set("uOpacity", opacity);
    texture.bind(0);
    quad_.draw(stats);
    gl.Enable(GL_DEPTH_TEST);
}

void ThemeOverlay::render(const Viewport& viewport, SceneFormat format) {
    format_ = format;
    if (!open_ || !ready_) {
        return;
    }
    layout_ = layoutFor(format, themes().size());
    const std::string key = activeTheme().id + '|' + std::to_string(themeVersion()) + '|' +
                            std::to_string(pressedRow_) + '|' + (pressedClose_ ? 'c' : 'o') + '|' +
                            std::to_string(format.width) + 'x' + std::to_string(format.height) + '|' +
                            cdpack::text("parametres.titre");
    if (label_.begin(key, layout_.panel.w, layout_.panel.h, viewport.scale)) {
        paint(label_.surface, layout_);
        label_.commit();
    }
    drawQuad(viewport, format, {0, 0, format.width, format.height}, white_, glm::vec4(0, 0, 0, 1), 0.6f);
    drawQuad(viewport, format, layout_.panel, label_.texture, glm::vec4(1), 1.0f);
}

void ThemeOverlay::renderBadge(const Viewport& viewport, SceneFormat format) {
    format_ = format;
    if (open_ || !ready_) {
        return;
    }
    const Rect rect = badgeRect(format);
    const Theme& active = activeTheme();
    const std::string key = active.id + '|' + std::to_string(rect.w);
    if (badge_.begin(key, rect.w, rect.h, viewport.scale)) {
        const glm::vec3 ink = vec(active.preview[2]) * 0.5f + glm::vec3(0.4f);
        Surface& s = badge_.surface;
        s.fillRect(0, 0, rect.w, rect.h, rgba(glm::vec3(0.04f), 0.55f), 10);
        // Trois curseurs de réglage
        const float ys[3] = {rect.h * 0.28f, rect.h * 0.5f, rect.h * 0.72f};
        const float knobs[3] = {0.65f, 0.3f, 0.5f};
        for (int i = 0; i < 3; ++i) {
            s.fillRect(rect.w * 0.2f, ys[i] - 1.0f, rect.w * 0.6f, 2.0f, rgba(ink, 0.7f), 1);
            s.fillRect(rect.w * (0.2f + 0.6f * knobs[i]) - 3.5f, ys[i] - 4.5f, 7.0f, 9.0f, rgba(ink), 2);
        }
        badge_.commit();
    }
    drawQuad(viewport, format, rect, badge_.texture, glm::vec4(1), 0.55f);
}

} // namespace cdp3d
