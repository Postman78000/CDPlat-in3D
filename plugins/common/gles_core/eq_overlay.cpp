#include "eq_overlay.h"

#include "core/equalizer.h"
#include "embedded.h"
#include "plugins/common/ui_pack/key_bindings.h"
#include "plugins/common/ui_pack/messages.h"
#include "ui_assets.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cdp3d {

namespace {

constexpr float kMargin = 14.0f;
constexpr float kScaleWidth = 38.0f;
// Format portrait : colonnes assez larges pour le doigt, le reste défile horizontalement
constexpr float kScrollColumn = 46.0f;
constexpr float kScrollStrip = 44.0f;
constexpr float kMessageMs = 2500.0;

Rgba rgba(glm::vec3 color, float alpha = 1.0f) {
    const auto channel = [](float v) {
        return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    return {channel(color.r), channel(color.g), channel(color.b), channel(alpha)};
}

std::string decibels(float db) {
    char text[24];
    std::snprintf(text, sizeof(text), db > 0 ? "+%.1f" : "%.1f", static_cast<double>(db));
    std::string out = text;
    std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

// Titre de la fenêtre : l'appareil réglé et, au lecteur USB, la courbe de l'album en cours
std::string eqTitle(cdp::EqDevice device) {
    const char* legend = device == cdp::EqDevice::Cd      ? "commun.legende.cd"
                         : device == cdp::EqDevice::Tuner ? "commun.legende.tuner"
                                                          : "commun.legende.usb";
    std::string name = cdpack::text(legend);
    int style = -1;
    if (device == cdp::EqDevice::Usb && cdp::albumCurve(style)) {
        name = style < 0 ? cdpack::text("egaliseur.album")
                         : cdpack::text("egaliseur.style." + std::string(cdp::eqStyleId(style)));
    }
    return cdpack::text("egaliseur.titre_style", {{"style", name}});
}

} // namespace

// ------------------------------------------------------------------ géométrie
EqOverlay::Layout EqOverlay::layoutFor(SceneFormat format) {
    Layout l;
    const float width = std::min(format.width - 40.0f, 1180.0f);
    // Format portrait : panneau plus haut, curseurs plus longs sous le doigt
    const float height = std::min(format.height - 24.0f, format.height > format.width ? 760.0f : 500.0f);
    l.panel = {(format.width - width) / 2, (format.height - height) / 2, width, height};
    const bool tight = height < 320.0f;
    const bool portrait = format.height > format.width;
    // Format portrait : titre et valeur sur deux lignes, trop longs pour la largeur
    const float titleHeight = tight ? 26.0f : (portrait ? 56.0f : 34.0f);
    const float buttonHeight = tight ? 30.0f : 40.0f;
    const float labelHeight = tight ? 14.0f : (portrait ? kScrollStrip : 18.0f);
    const Rect inner = l.panel.inset(kMargin);
    l.title = {inner.x, inner.y, inner.w, titleHeight};
    const float buttonTop = inner.y + inner.h - buttonHeight;
    const float slidersTop = l.title.y + titleHeight + 6;
    const float slidersBottom = buttonTop - 8 - labelHeight;
    l.scale = {inner.x, slidersTop, kScaleWidth, slidersBottom - slidersTop};
    l.sliders = {inner.x + kScaleWidth, slidersTop, inner.w - kScaleWidth, slidersBottom - slidersTop};
    l.content = l.sliders.w;
    if (portrait) {
        l.content = std::max(l.sliders.w, kScrollColumn * static_cast<float>(cdp::kEqBands));
        l.strip = {l.sliders.x, slidersBottom, l.sliders.w, buttonTop - slidersBottom};
    }
    l.styleList = {inner.x + kScaleWidth, slidersTop, inner.w - kScaleWidth,
                   slidersBottom - slidersTop + (portrait ? 0.0f : labelHeight)};
    const float gap = portrait ? 6.0f : 10.0f;
    const float each = std::min(190.0f, (inner.w - gap * (ButtonCount - 1)) / ButtonCount);
    const float total = each * ButtonCount + gap * (ButtonCount - 1);
    float x = inner.x + (inner.w - total) / 2;
    for (int i = 0; i < ButtonCount; ++i) {
        l.buttons[static_cast<size_t>(i)] = {x, buttonTop, each, buttonHeight};
        x += each + gap;
    }
    return l;
}

float EqOverlay::maxScroll(const Layout& layout) {
    return std::max(0.0f, layout.content - layout.sliders.w);
}

Rect EqOverlay::column(const Layout& layout, int band) {
    const float w = layout.content / static_cast<float>(cdp::kEqBands);
    return {layout.sliders.x + w * static_cast<float>(band) - layout.scroll, layout.sliders.y, w,
            layout.sliders.h};
}

Rect EqOverlay::track(const Layout& layout, int band) {
    const Rect c = column(layout, band);
    return {c.cx() - 3, c.y + 9, 6, c.h - 18};
}

float EqOverlay::gainAt(const Layout& layout, float y) {
    const Rect t = track(layout, 0);
    const float ratio = std::clamp((y - t.y) / t.h, 0.0f, 1.0f);
    return cdp::kEqRangeDb - ratio * 2 * cdp::kEqRangeDb;
}

int EqOverlay::bandAt(const Layout& layout, Point at) {
    if (at.x < layout.sliders.x || at.x >= layout.sliders.x + layout.sliders.w ||
        at.y < layout.sliders.y - 4 || at.y > layout.sliders.y + layout.sliders.h + 4) {
        return -1;
    }
    const float w = layout.content / static_cast<float>(cdp::kEqBands);
    return std::clamp(static_cast<int>((at.x - layout.sliders.x + layout.scroll) / w), 0,
                      cdp::kEqBands - 1);
}

Rect EqOverlay::styleRow(const Layout& layout, int style) {
    const float h = layout.styleList.h / static_cast<float>(cdp::kEqStyleCount);
    return {layout.styleList.x, layout.styleList.y + h * static_cast<float>(style), layout.styleList.w, h};
}

int EqOverlay::styleAt(const Layout& layout, Point at) {
    for (int i = 0; i < cdp::kEqStyleCount; ++i) {
        if (styleRow(layout, i).contains(at)) {
            return i;
        }
    }
    return -1;
}

int EqOverlay::buttonAt(const Layout& layout, Point at) {
    for (int i = 0; i < ButtonCount; ++i) {
        if (layout.buttons[static_cast<size_t>(i)].contains(at)) {
            return i;
        }
    }
    return -1;
}

// ------------------------------------------------------------------ vie
bool EqOverlay::create(std::string& error) {
    destroy();
    std::string fontError;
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

void EqOverlay::destroy() {
    open_ = false;
    if (!ready_ && !program_created_) {
        return;   // jamais créée : aucune ressource graphique à libérer
    }
    program_created_ = false;
    ready_ = false;
    quad_.destroy();
    white_.destroy();
    label_.texture.destroy();
    label_.key.clear();
    program_.destroy();
}

void EqOverlay::open(glm::vec3 ink, cdp::EqDevice device) {
    device_ = device;
    cdp::syncEqualizerFromDisk(device_);
    ink_ = ink;
    open_ = true;
    dragBand_ = -1;
    pressedButton_ = -1;
    dragging_ = false;
    scrolling_ = false;
    changed_ = false;
    message_.clear();
    styleListOpen_ = false;
    label_.key.clear();
    // Portrait : la bande suivie est au milieu de la zone visible
    layout_ = layoutFor(format_);
    scroll_ = 0;
    if (scrolls(layout_)) {
        scroll_ = std::clamp(column(layout_, focus_).cx() - layout_.sliders.x - layout_.sliders.w / 2,
                             0.0f, maxScroll(layout_));
    }
}

void EqOverlay::showFocus() {
    layout_ = layoutFor(format_);
    if (!scrolls(layout_)) {
        scroll_ = 0;
        return;
    }
    const float w = layout_.content / static_cast<float>(cdp::kEqBands);
    const float left = w * static_cast<float>(focus_);
    if (left < scroll_) {
        scroll_ = left;
    } else if (left + w > scroll_ + layout_.sliders.w) {
        scroll_ = left + w - layout_.sliders.w;
    }
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll(layout_));
}

void EqOverlay::close() {
    if (open_ && changed_) {
        cdp::saveEqualizerToDisk(device_);
    }
    open_ = false;
    dragBand_ = -1;
    pressedButton_ = -1;
    changed_ = false;
}

void EqOverlay::say(const std::string& text) {
    message_ = text;
    messageUntil_ = now_ + kMessageMs;
}

bool EqOverlay::update(double nowMs) {
    now_ = nowMs;
    if (open_ && !message_.empty() && now_ >= messageUntil_) {
        message_.clear();
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ contacts
void EqOverlay::setBand(int band, float db) {
    if (band < 0) {
        return;
    }
    cdp::equalizerSettings(device_).setGain(band, std::fabs(db) < cdp::kEqStepDb ? 0.0f : db);
    focus_ = band;
    changed_ = true;
}

void EqOverlay::press(int button) {
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    switch (button) {
        case Flat:
            settings.reset();
            changed_ = true;
            break;
        case Enable:
            settings.setEnabled(!settings.enabled());
            changed_ = true;
            break;
        case Save:
            cdp::saveEqualizerToDisk(device_);
            say(cdp::savePreset(device_) ? cdpack::text("egaliseur.enregistre")
                                  : cdpack::text("egaliseur.erreur"));
            break;
        case Styles:
            styleListOpen_ = !styleListOpen_;
            break;
        case Load:
            if (!cdp::presetExists(device_)) {
                say(cdpack::text("egaliseur.preset_absent"));
            } else if (cdp::loadPreset(device_)) {
                changed_ = true;
                say(cdpack::text("egaliseur.charge"));
            } else {
                say(cdpack::text("egaliseur.erreur"));
            }
            break;
        case Close:
            close();
            break;
        default:
            break;
    }
}

bool EqOverlay::pointerDown(Point at) {
    if (!open_) {
        return false;
    }
    layout_ = layoutFor(format_);
    layout_.scroll = scroll_;
    if (!layout_.panel.contains(at)) {
        close();   // un contact hors de la fenêtre la referme
        return true;
    }
    if (styleListOpen_ && layout_.styleList.contains(at)) {
        const int style = styleAt(layout_, at);
        if (style >= 0) {
            cdp::equalizerSettings(device_).setGains(cdp::eqStyleGains(style));
            cdp::equalizerSettings(device_).setEnabled(true);
            cdp::saveEqualizerToDisk(device_);
            say(cdpack::text("egaliseur.style." + std::string(cdp::eqStyleId(style))));
        }
        styleListOpen_ = false;
        return true;
    }
    pressedButton_ = buttonAt(layout_, at);
    if (pressedButton_ < 0 && layout_.strip.w > 0 && layout_.strip.contains(at)) {
        scrolling_ = true;   // la bande sous les curseurs fait défiler les colonnes
        scrollStartX_ = at.x;
        scrollStart_ = scroll_;
        return true;
    }
    const int band = bandAt(layout_, at);
    if (pressedButton_ < 0 && band >= 0) {
        dragging_ = true;
        dragBand_ = band;
        setBand(band, gainAt(layout_, at.y));
    }
    return true;
}

bool EqOverlay::pointerMove(Point at) {
    if (!open_) {
        return false;
    }
    if (scrolling_) {
        scroll_ = std::clamp(scrollStart_ - (at.x - scrollStartX_), 0.0f, maxScroll(layout_));
        layout_.scroll = scroll_;
        return true;
    }
    if (dragging_) {
        const int band = bandAt(layout_, {at.x, layout_.sliders.y + 1});
        if (band >= 0) {
            dragBand_ = band;   // le doigt peut passer d'une colonne à l'autre
        }
        setBand(dragBand_, gainAt(layout_, at.y));
    }
    return true;
}

bool EqOverlay::pointerUp(Point at) {
    if (!open_) {
        return false;
    }
    const int released = buttonAt(layout_, at);
    if (pressedButton_ >= 0 && released == pressedButton_) {
        press(pressedButton_);
    }
    pressedButton_ = -1;
    scrolling_ = false;
    if (dragging_ && changed_) {
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    }
    dragging_ = false;
    dragBand_ = -1;
    return true;
}

void EqOverlay::pointerCancel() {
    scrolling_ = false;
    pressedButton_ = -1;
    dragging_ = false;
    dragBand_ = -1;
}

bool EqOverlay::wheel(Point at, int direction) {
    if (!open_) {
        return false;
    }
    Layout layout = layoutFor(format_);
    layout.scroll = scroll_;
    const int band = bandAt(layout, at);
    if (band >= 0) {
        // Vers le haut (direction < 0) : le curseur monte
        setBand(band, cdp::equalizerSettings(device_).gain(band) - static_cast<float>(direction) * cdp::kEqStepDb);
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    }
    return true;
}

bool EqOverlay::key(const std::string& name) {
    if (!open_) {
        return false;
    }
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    const std::string action = cdpack::keyCommand("egaliseur", "fenetre", name);
    if (styleListOpen_ && action == "fermer") {
        styleListOpen_ = false;   // la liste des styles se ferme avant la fenêtre
    } else if (action == "fermer") {
        close();
    } else if (action == "precedent") {
        focus_ = std::max(0, focus_ - 1);
        showFocus();
    } else if (action == "suivant") {
        focus_ = std::min(cdp::kEqBands - 1, focus_ + 1);
        showFocus();
    } else if (action == "plus" || action == "moins") {
        setBand(focus_, settings.gain(focus_) + (action == "plus" ? 1 : -1) * cdp::kEqStepDb);
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    } else if (action == "zero") {
        setBand(focus_, 0);
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    } else if (action == "plat") {
        press(Flat);
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    }
    return true;   // le clavier reste à la fenêtre tant qu'elle est ouverte
}

// ------------------------------------------------------------------ dessin
void EqOverlay::paint(Surface& surface, const Layout& layout) {
    const cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    const float ox = layout.panel.x;
    const float oy = layout.panel.y;
    const auto at = [&](const Rect& r) { return Rect{r.x - ox, r.y - oy, r.w, r.h}; };
    const bool enabled = settings.enabled();
    const float live = enabled ? 1.0f : 0.4f;
    const glm::vec3 ink = ink_;
    const Rgba dim = rgba(ink, 0.22f * live);
    const Rgba mid = rgba(ink, 0.55f * live);
    const Rgba strong = rgba(ink * 0.5f + glm::vec3(0.5f), live);

    // Cadre de métal brossé comme celui de la fenêtre Bluetooth : biseau, fond d'afficheur en creux
    const float pw = layout.panel.w;
    const float ph = layout.panel.h;
    const float frame = 8.0f;
    surface.fillRect(0, 0, pw, ph, rgba(glm::vec3(0.16f)), 13);
    surface.fillRect(1, 1, pw - 2, ph - 2, rgba(glm::vec3(0.80f, 0.77f, 0.71f)), 12);
    for (float y = 3; y < ph - 3; y += 3) {   // brossage
        surface.fillRect(2, y, pw - 4, 1, rgba(glm::vec3(((static_cast<int>(y) * 7) % 5 < 2) ? 1.0f : 0.45f), 0.12f));
    }
    surface.fillRect(4, 1, pw - 8, 1.5f, rgba(glm::vec3(1.0f), 0.75f));            // reflet haut
    surface.fillRect(4, ph - 2.5f, pw - 8, 1.5f, rgba(glm::vec3(0.0f), 0.30f));    // ombre basse
    surface.fillRect(frame - 1, frame - 1, pw - 2 * frame + 2, ph - 2 * frame + 2,
                     rgba(glm::vec3(0.05f), 0.9f), 8);                              // arête du creux
    surface.fillRect(frame, frame, pw - 2 * frame, ph - 2 * frame,
                     rgba(ink * 0.04f + glm::vec3(0.015f)), 7);
    surface.fillRect(frame + 6, frame, pw - 2 * frame - 12, 2, rgba(ink, 0.6f));
    surface.fillRect(frame + 6, ph - frame - 2, pw - 2 * frame - 12, 2, rgba(ink, 0.6f));

    // Titre et valeur de la bande suivie, ou message
    const Rect title = at(layout.title);
    const bool stacked = title.h > 40.0f;
    std::string heading = eqTitle(device_);
    if (!enabled) {
        heading += "  -  " + cdpack::text("egaliseur.coupe");
    }
    float headingSize = std::min(22.0f, title.h * 0.7f);
    const float headingWidth = font_.textWidth(heading, headingSize, 3);
    if (headingWidth > title.w) {
        headingSize *= title.w / headingWidth;
    }
    font_.draw(surface, heading, title.x, title.y + title.h * (stacked ? 0.28f : 0.5f), headingSize,
               rgba(ink), 3);
    std::string note = message_;
    if (note.empty() && focus_ >= 0) {
        note = cdpack::text("egaliseur.valeur",
                            {{"freq", cdp::eqBandLabel(focus_)}, {"gain", decibels(settings.gain(focus_))}});
    }
    const float noteSize = std::min(18.0f, title.h * 0.6f);
    const float noteWidth = font_.textWidth(note, noteSize, 1.5f);
    font_.draw(surface, note, title.x + title.w - noteWidth, title.y + title.h * (stacked ? 0.76f : 0.5f),
               noteSize, rgba(message_.empty() ? ink * 0.7f + glm::vec3(0.3f) : glm::vec3(1)), 1.5f);

    // Échelle et lignes de repère
    const Rect scale = at(layout.scale);
    const Rect sliders = at(layout.sliders);
    const Rect t0 = track(layout, 0);
    const float top = t0.y - oy;
    const float span = t0.h;
    for (const int mark : {12, 6, 0, -6, -12}) {
        const float y = top + (cdp::kEqRangeDb - static_cast<float>(mark)) / (2 * cdp::kEqRangeDb) * span;
        surface.fillRect(sliders.x, y - (mark == 0 ? 1.0f : 0.5f), sliders.w, mark == 0 ? 2.0f : 1.0f,
                         mark == 0 ? mid : dim);
        const std::string label = mark > 0 ? "+" + std::to_string(mark) : std::to_string(mark);
        const float size = std::min(13.0f, scale.w * 0.34f);
        font_.draw(surface, label, scale.x + scale.w - font_.textWidth(label, size) - 4, y, size, mid);
    }

    // Curseurs ; en portrait, seules les colonnes dont le centre est dans la zone visible
    const bool scrollable = scrolls(layout);
    for (int band = 0; band < cdp::kEqBands; ++band) {
        const Rect col = at(column(layout, band));
        if (scrollable && (col.cx() < sliders.x || col.cx() > sliders.x + sliders.w)) {
            continue;
        }
        const Rect trk = at(track(layout, band));
        const float gain = settings.gain(band);
        const bool selected = band == focus_ || band == dragBand_;
        surface.fillRect(trk.x, trk.y, trk.w, trk.h, dim, 3);
        const float knobY = trk.y + (cdp::kEqRangeDb - gain) / (2 * cdp::kEqRangeDb) * trk.h;
        const float zero = trk.y + trk.h / 2;
        // Remplissage entre le zéro et le curseur
        surface.fillRect(trk.x, std::min(knobY, zero), trk.w, std::fabs(knobY - zero), mid, 2);
        const float knobW = std::min(col.w - 3.0f, scrollable ? 38.0f : 22.0f);
        const float knobH = std::min(scrollable ? 24.0f : 14.0f, trk.h / 10);
        surface.fillRect(col.cx() - knobW / 2, knobY - knobH / 2, knobW, knobH,
                         selected ? rgba(glm::vec3(1), live) : strong, 3);
        surface.fillRect(col.cx() - knobW / 2 + 2, knobY - 0.75f, knobW - 4, 1.5f,
                         rgba(ink * 0.3f, 0.9f), 0);
        // Étiquette de fréquence
        const std::string label = cdp::eqBandLabel(band);
        const float size = scrollable ? 15.0f : std::min(10.5f, col.w * 0.52f);
        const float width = font_.textWidth(label, size);
        const float labelY = scrollable ? col.y + col.h + 14.0f
                                        : col.y + col.h + (layout.buttons[0].y - layout.sliders.y - layout.sliders.h) * 0.36f;
        font_.draw(surface, label, col.cx() - width / 2, labelY, size,
                   selected ? rgba(glm::vec3(1)) : mid);
    }
    // Barre de défilement : la part visible des colonnes
    if (scrollable) {
        const Rect strip = at(layout.strip);
        const float barY = strip.y + strip.h - 10;
        const float ratio = layout.sliders.w / layout.content;
        const float barW = strip.w * ratio;
        const float barX = strip.x + (strip.w - barW) * (layout.scroll / maxScroll(layout));
        surface.fillRect(strip.x, barY, strip.w, 4, dim, 2);
        surface.fillRect(barX, barY, barW, 4, scrolling_ ? strong : mid, 2);
    }

    // Liste des styles de musique, par-dessus les curseurs
    if (styleListOpen_) {
        const Rect list = at(layout.styleList);
        surface.fillRect(list.x, list.y, list.w, list.h, rgba(glm::vec3(0.03f), 0.97f), 6);
        surface.fillRect(list.x, list.y, list.w, 1.5f, rgba(ink, 0.6f), 0);
        for (int style = 0; style < cdp::kEqStyleCount; ++style) {
            const Rect row = at(styleRow(layout, style));
            surface.fillRect(row.x + 6, row.y + 2, row.w - 12, row.h - 4, rgba(ink, 0.14f), 5);
            const std::string name = cdpack::text("egaliseur.style." + std::string(cdp::eqStyleId(style)));
            const float size = std::min(22.0f, row.h * 0.5f);
            font_.draw(surface, name, row.x + 18, row.y + row.h / 2, size,
                       rgba(ink * 0.4f + glm::vec3(0.6f)), 2.0f);
        }
    }

    // Boutons
    for (int i = 0; i < ButtonCount; ++i) {
        const Rect r = at(layout.buttons[static_cast<size_t>(i)]);
        const bool down = pressedButton_ == i;
        const bool lit = i == Enable && enabled;
        surface.fillRect(r.x, r.y, r.w, r.h, rgba(ink, down ? 0.55f : lit ? 0.32f : 0.14f), 6);
        surface.fillRect(r.x, r.y, r.w, 1.5f, rgba(ink, 0.5f), 0);
        std::string label;
        switch (i) {
            case Flat: label = cdpack::text("egaliseur.plat"); break;
            case Styles: label = cdpack::text("egaliseur.styles"); break;
            case Enable: label = enabled ? cdpack::text("egaliseur.actif") : cdpack::text("egaliseur.coupe"); break;
            case Load: label = cdpack::text("egaliseur.lecture"); break;
            case Save: label = cdpack::text("egaliseur.enregistrer"); break;
            default: label = cdpack::text("egaliseur.fermer"); break;
        }
        const float size = std::min(18.0f, r.h * 0.46f);
        float width = font_.textWidth(label, size, 1.5f);
        float fit = size;
        if (width > r.w - 8) {
            fit = size * (r.w - 8) / width;
            width = r.w - 8;
        }
        font_.draw(surface, label, r.x + (r.w - width) / 2, r.y + r.h / 2, fit,
                   rgba(down || lit ? glm::vec3(1) : ink * 0.6f + glm::vec3(0.4f)), 1.5f);
    }
}

void EqOverlay::render(const Viewport& viewport, SceneFormat format) {
    format_ = format;
    if (!open_ || !ready_) {
        return;
    }
    layout_ = layoutFor(format);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll(layout_));
    layout_.scroll = scroll_;
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    const std::string key = std::to_string(static_cast<int>(device_)) + std::to_string(settings.version()) + '|' + std::to_string(scroll_) + '|' + (styleListOpen_ ? 'S' : 's') + '|' + std::to_string(focus_) + '|' +
                            std::to_string(dragBand_) + '|' + std::to_string(pressedButton_) + '|' +
                            message_ + '|' + std::to_string(ink_.r + ink_.g * 3 + ink_.b * 7) + '|' +
                            std::to_string(format.width);
    if (label_.begin(key, layout_.panel.w, layout_.panel.h, viewport.scale)) {
        paint(label_.surface, layout_);
        label_.commit();
    }

    // Repère de la scène (y vers le haut) vers la fenêtre, comme les façades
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
    const auto draw = [&](const Rect& r, const Texture& texture, glm::vec4 tint, float opacity) {
        const glm::mat4 model = glm::scale(
            glm::translate(glm::mat4(1), glm::vec3(r.cx(), format.height - r.cy(), 0.0f)),
            glm::vec3(r.w, r.h, 1.0f));
        program_.set("uModel", model);
        program_.set("uTint", tint);
        program_.set("uOpacity", opacity);
        texture.bind(0);
        quad_.draw(stats);
    };
    draw({0, 0, format.width, format.height}, white_, glm::vec4(0, 0, 0, 1), 0.6f);
    draw(layout_.panel, label_.texture, glm::vec4(1), 1.0f);
    gl.Enable(GL_DEPTH_TEST);
}

} // namespace cdp3d
