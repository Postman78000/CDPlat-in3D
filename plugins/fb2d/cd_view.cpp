#include "cd_view.h"

#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/scene_constants.h"

#include <algorithm>
#include <cmath>

namespace fb2d {

namespace {

constexpr double kBlinkMs = 500;   // Lecture/Pause en pause : 1 Hz, 50 %

int scaled(float value, float scale) { return static_cast<int>(std::lround(value * scale)); }

} // namespace

long long CdView::Scroll::ticks(const std::string& value, double nowMs, double tickMs) {
    if (since < 0 || value != text) {
        text = value;
        since = nowMs;
    }
    return static_cast<long long>((nowMs - since) / tickMs);
}

bool CdView::load(const AssetSet& assets, const cdp3d::SceneLayout& layout, float decayMs,
                  std::string& error) {
    assets_ = &assets;
    layout_ = layout;
    decayMs_ = decayMs;
    scale_ = assets.scale();
    rows_ = std::max(1, layout.equalizerRows);
    background_ = assets.image(assets.description().value("fond", "fond.png"));
    if (!background_) {
        error = "fond introuvable";
        return false;
    }
    const nlohmann::json& power = assets.description()["sous_tension"];
    if (power.is_object() && power.contains("fichier")) {
        powered_ = assets.image(power["fichier"].get<std::string>());
        poweredBox_ = rectFrom(power["rect"]);
    }
    popupFiles_.assign(3, "");
    const char* popupNames[] = {"popup_bluetooth", "popup_pin", "popup_ir"};
    for (const nlohmann::json& e : assets.description()["elements"]) {
        const std::string type = e.value("type", "");
        if (type == "touche") {
            Button b;
            b.name = e.value("nom", "");
            b.rect = rectFrom(e["rect"]);
            for (const auto& [state, file] : e["etats"].items()) {
                b.files[state] = file.get<std::string>();
            }
            buttons_.push_back(std::move(b));
        } else if (type == "volume") {
            volumeRect_ = rectFrom(e["rect"]);
            volumeFiles_.assign(11, "");
            for (const nlohmann::json& p : e["positions"]) {
                const int index = p.value("volume", 0) / 10;
                if (index >= 0 && index < 11) {
                    volumeFiles_[static_cast<size_t>(index)] = p.value("fichier", "");
                }
            }
        } else if (type == "cellules" && e.value("nom", "") == "analyseur") {
            equalizerRect_ = rectFrom(e["rect"]);
            litFile_ = e.value("image_allumee", "");
            for (const nlohmann::json& column : e["colonnes"]) {
                std::vector<IRect> cells;
                for (const nlohmann::json& cell : column["cellules"]) {
                    cells.push_back({column.value("x", 0), cell.value("y", 0), column.value("w", 0),
                                     cell.value("h", 0)});
                }
                columns_.push_back(std::move(cells));
            }
        } else if (type == "popup") {
            for (int i = 0; i < 3; ++i) {
                if (e.value("nom", "") == popupNames[i]) {
                    popupFiles_[static_cast<size_t>(i)] = e.value("fichier", "");
                }
            }
        }
    }
    // Deux lignes de texte, aux mêmes positions que la façade 3D
    const bool apart = layout.msg2.y > layout.msg1.y;
    const float half = std::floor(layout.lcdTop.h / 2);
    const float lineWidth = std::floor(layout.lcdTop.w * 0.9f);
    const cdp3d::Rect one{layout.msg1.x, layout.msg1.y, lineWidth,
                          apart ? layout.msg2.y - layout.msg1.y : half};
    const cdp3d::Rect two{layout.msg2.x, layout.msg2.y, lineWidth,
                          apart ? layout.lcdTop.y + layout.lcdTop.h - layout.msg2.y : half};
    const cdp3d::Rect lines[2] = {one, two};
    for (int i = 0; i < 2; ++i) {
        lineRects_[i] = {scaled(lines[i].x, scale_), scaled(lines[i].y, scale_),
                         scaled(lines[i].w, scale_), scaled(lines[i].h, scale_)};
    }
    // Pochette : dans son cadre, avec la même marge que la façade 3D
    const cdp3d::Rect art = layout.coverFrame.inset(layout.coverFrame.w * 0.075f);
    coverRect_ = {scaled(art.x, scale_), scaled(art.y, scale_), scaled(art.w, scale_), scaled(art.h, scale_)};
    shown_.assign(columns_.size(), 0.0f);
    const cdp3d::PopupLayouts popups(layout);
    popupPanels_[0] = popups.bt.panel;
    popupPanels_[1] = popups.pin.panel;
    popupPanels_[2] = popups.ir.panel;
    popupKey_.clear();
    popupPieces_.clear();
    return true;
}

void CdView::setCover(Image cover) {
    cover_ = std::move(cover);
    ++coverVersion_;
}

IRect CdView::buttonRect(const std::string& name) const {
    for (const Button& b : buttons_) {
        if (b.name == name) {
            return b.rect;
        }
    }
    return {};
}

std::string CdView::buttonState(const cdp3d::ViewState& view, const std::string& name,
                                const std::string& pressed, double nowMs) const {
    if (!view.power) {
        return pressed == name ? "enfonce" : "";
    }
    const cdp3d::ButtonState s = view.button(name);
    if (pressed == name) {
        return "enfonce";
    }
    if (!s.enabled) {
        return "desactive";
    }
    bool on = s.on;
    if (s.blinking) {
        on = static_cast<long long>(nowMs / kBlinkMs) % 2 == 0;
    }
    return on ? "on" : "eteint";
}

int CdView::popupIndex(const cdp3d::ViewState& view) const {
    if (view.btVisible) {
        return 0;
    }
    if (view.pinVisible) {
        return 1;
    }
    return view.irVisible ? 2 : -1;
}

bool CdView::needsFrame(const cdp3d::ViewState& view) const {
    if (!view.power) {
        return false;
    }
    // Recherche des appareils et question de la télécommande : textes qui défilent
    if ((view.btVisible && view.btLoading) || view.irVisible) {
        return true;
    }
    for (const auto& [name, state] : view.buttons) {
        if (state.blinking) {
            return true;
        }
    }
    const float lineWidth = std::floor(layout_.lcdTop.w * 0.9f);
    const bool fixed = view.lcdMessage && cdp3d::lcd::textWidth(view.lcdBottom, cdp3d::lcd::Config()) <= lineWidth + 4;
    return view.lcdEnabled && !view.lcdBottom.empty() && !fixed;
}

std::vector<int> CdView::shownLevels(const std::vector<int>& spectrum, double nowMs) {
    if (spectrum != lastSpectrum_) {
        const float rows = static_cast<float>(rows_);
        const float fall = decayMs_ > 0 ? static_cast<float>((nowMs - levelsAt_) / decayMs_) * rows : rows;
        levelsAt_ = nowMs;
        for (size_t i = 0; i < shown_.size(); ++i) {
            const float level = i < spectrum.size() ? std::clamp(static_cast<float>(spectrum[i]), 0.0f, rows) : 0.0f;
            shown_[i] = std::max(level, shown_[i] - fall);
        }
        lastSpectrum_ = spectrum;
    }
    std::vector<int> levels(shown_.size());
    for (size_t i = 0; i < shown_.size(); ++i) {
        levels[i] = static_cast<int>(std::lround(shown_[i]));
    }
    return levels;
}

void CdView::renderLines(const cdp3d::ViewState& view, double nowMs, Drawn& now) {
    now.lineOne.clear();
    now.lineTwo.clear();
    if (!now.lcd) {
        return;
    }
    const cdp3d::lcd::Config cfg;
    const float lineWidth = std::floor(layout_.lcdTop.w * 0.9f);
    now.lineOne = view.lcdTop;
    const bool fixed = view.lcdMessage && cdp3d::lcd::textWidth(view.lcdBottom, cfg) <= lineWidth + 4;
    const long long ticks = scroll_.ticks(view.lcdBottom, nowMs, cdp3d::sceneConstants().tickMs);
    // Un texte vide ne défile pas : sa clé ne change pas avec le temps
    const bool moving = !fixed && !view.lcdBottom.empty();
    now.lineTwo = view.lcdBottom + (moving ? "|" + std::to_string(ticks) : std::string("|f"));
    if (surfaceKeys_[0] != now.lineOne) {
        surfaceKeys_[0] = now.lineOne;
        surfaces_[0].reset(lineWidth, static_cast<float>(lineRects_[0].h) / scale_, scale_);
        cdp3d::lcd::renderScroll(surfaces_[0], view.lcdTop, 0, false, cfg);
    }
    if (surfaceKeys_[1] != now.lineTwo) {
        surfaceKeys_[1] = now.lineTwo;
        surfaces_[1].reset(lineWidth, static_cast<float>(lineRects_[1].h) / scale_, scale_);
        cdp3d::lcd::renderScroll(surfaces_[1], view.lcdBottom, ticks, !fixed, cfg);
    }
}

IRect CdView::popupRect(int popup) const {
    if (popup < 0 || popup > 2) {
        return {};
    }
    const cdp3d::Rect& r = popupPanels_[popup];
    return {scaled(r.x, scale_), scaled(r.y, scale_), scaled(r.w, scale_), scaled(r.h, scale_)};
}

void CdView::renderPopup(const cdp3d::ViewState& view, double nowMs, Drawn& now) {
    now.popupText.clear();
    if (now.popup < 0) {
        popupKey_.clear();
        popupPieces_.clear();
        return;
    }
    const cdp3d::PopupLayouts popups(layout_);
    const double tickMs = cdp3d::sceneConstants().tickMs;
    const int lines = static_cast<int>(popups.bt.lines.size());
    long long ticks = 0;
    std::string key = std::to_string(now.popup);
    if (now.popup == 0 && view.btLoading) {
        ticks = popupScroll_.ticks(cdpack::text("cd.fenetre.bluetooth.chargement"), nowMs, tickMs);
        key += "|l" + std::to_string(ticks);
    } else if (now.popup == 0) {
        key += "|" + std::to_string(view.btSelected);
        for (const cdp3d::BtItem& item : view.btItems) {
            key += (item.connected ? "|c" : "|-") + item.label;
        }
    } else if (now.popup == 1) {
        key += "|" + view.pinDigits;
    } else {
        ticks = popupScroll_.ticks(view.irQuestion, nowMs, tickMs);
        key += "|" + view.irQuestion + std::to_string(ticks) + "|" + view.irStatus;
    }
    now.popupText = key;
    if (key == popupKey_) {
        return;
    }
    popupKey_ = key;
    popupPieces_.clear();
    const auto piece = [this](const cdp3d::Rect& r) -> cdp3d::Surface& {
        popupPieces_.push_back({{scaled(r.x, scale_), scaled(r.y, scale_), scaled(r.w, scale_), scaled(r.h, scale_)}, {}});
        popupPieces_.back().surface.reset(r.w, r.h, scale_);
        return popupPieces_.back().surface;
    };

    if (now.popup == 0) {
        if (lines == 0) {
            return;
        }
        const float zoom = layout_.btZoom;
        cdp3d::lcd::Config cfg;
        cfg.dotSize = std::max(1, static_cast<int>(std::lround(2 * zoom)));
        cfg.dotGap = std::max(0, static_cast<int>(std::lround(zoom)));
        cfg.charGap = std::max(0, static_cast<int>(std::lround(2 * zoom)));
        cfg.scrollSpeedPx = std::max(1, static_cast<int>(std::lround(2 * zoom)));
        cfg.drawSeparators = false;
        if (view.btLoading) {
            cdp3d::lcd::renderScroll(piece(popups.bt.lines[static_cast<size_t>(lines / 2)]),
                                     cdpack::text("cd.fenetre.bluetooth.chargement"), ticks, true, cfg);
            return;
        }
        const int count = static_cast<int>(view.btItems.size());
        const int first = cdp3d::firstVisibleItem(count, view.btSelected, lines);
        for (int line = 0; line < lines; ++line) {
            const int index = first + line;
            if (index < 0 || index >= count) {
                continue;
            }
            const cdp3d::Rect& r = popups.bt.lines[static_cast<size_t>(line)];
            const cdp3d::BtItem& item = view.btItems[static_cast<size_t>(index)];
            cdp3d::lcd::Config own = cfg;
            if (index == view.btSelected) {
                piece(r).fillRect(0, 0, r.w, r.h, {255, 130, 80, 140});
                own.color = {255, 255, 255, 255};
            }
            cdp3d::lcd::renderLine(piece(r), item.label, item.connected, own);
        }
    } else if (now.popup == 1) {
        // Le titre et le pavé sont dans l'image ; seuls les chiffres saisis sont écrits
        const cdp3d::Rect& r = popups.pin.digits;
        const float pitch = std::max(1.0f, r.h / 11);
        cdp3d::lcd::drawMatrix(piece(r), (view.pinDigits + "______").substr(0, 6), 10, (r.h - 7 * pitch) / 2, pitch,
                               {120, 220, 255, 255});
    } else {
        for (int row = 1; row < 3 && row < static_cast<int>(popups.ir.rows.size()); ++row) {
            cdp3d::lcd::Config cfg;
            cfg.color = row == 1 ? cdp3d::Rgba{255, 255, 255, 255} : cdp3d::Rgba{210, 255, 210, 255};
            cfg.scrollSpeedPx = 8;
            cfg.drawSeparators = false;
            cdp3d::lcd::renderScroll(piece(popups.ir.rows[static_cast<size_t>(row)]),
                                     row == 1 ? view.irQuestion : view.irStatus, ticks, row == 1, cfg);
        }
    }
}

void CdView::repaint(Canvas& canvas, const IRect& area, const Drawn& now) {
    if (now.popup >= 0) {
        const std::shared_ptr<const Image> popup = piece(popupFiles_[static_cast<size_t>(now.popup)]);
        canvas.copy(popup ? *popup : *background_, 0, 0, area);
        for (const Piece& part : popupPieces_) {
            if (part.rect.intersects(area)) {
                canvas.blend(part.surface, part.rect.x, part.rect.y, area);
            }
        }
        return;
    }
    canvas.copy(*background_, 0, 0, area);
    if (!now.power) {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            if (!now.buttons[i].empty() && buttons_[i].rect.intersects(area)) {
                const auto file = buttons_[i].files.find(now.buttons[i]);
                if (file != buttons_[i].files.end()) {
                    if (const auto image = piece(file->second)) {
                        canvas.copy(*image, buttons_[i].rect.x, buttons_[i].rect.y, area);
                    }
                }
            }
        }
        return;
    }
    if (powered_ && poweredBox_.intersects(area)) {
        canvas.copy(*powered_, poweredBox_.x, poweredBox_.y, area);
    }
    for (size_t i = 0; i < buttons_.size(); ++i) {
        if (!buttons_[i].rect.intersects(area)) {
            continue;
        }
        const auto file = buttons_[i].files.find(now.buttons[i]);
        if (file != buttons_[i].files.end()) {
            if (const auto image = piece(file->second)) {
                canvas.copy(*image, buttons_[i].rect.x, buttons_[i].rect.y, area);
            }
        }
    }
    if (now.volume >= 0 && volumeRect_.intersects(area)) {
        if (const auto image = piece(volumeFiles_[static_cast<size_t>(now.volume)])) {
            canvas.copy(*image, volumeRect_.x, volumeRect_.y, area);
        }
    }
    if (now.cover != 0 && coverRect_.intersects(area)) {
        canvas.blend(cover_, coverRect_.x, coverRect_.y, area);
    }
    if (now.lcd) {
        for (int i = 0; i < 2; ++i) {
            if (lineRects_[i].intersects(area)) {
                canvas.blend(surfaces_[i], lineRects_[i].x, lineRects_[i].y, area);
            }
        }
    }
    if (now.eq && !litFile_.empty() && equalizerRect_.intersects(area)) {
        if (const auto lit = piece(litFile_)) {
            for (size_t c = 0; c < columns_.size(); ++c) {
                const int on = c < now.levels.size() ? now.levels[c] : 0;
                const std::vector<IRect>& cells = columns_[c];
                for (int r = 0; r < on && r < static_cast<int>(cells.size()); ++r) {
                    const IRect& cell = cells[cells.size() - 1 - static_cast<size_t>(r)];
                    const IRect part = cell.intersect(area);
                    if (part.empty()) {
                        continue;
                    }
                    // La cellule allumée est prise dans l'image « tout allumé », posée sur l'analyseur
                    canvas.copy(*lit, equalizerRect_.x, equalizerRect_.y, part);
                }
            }
        }
    }
}

IRect CdView::update(Canvas& canvas, const cdp3d::ViewState& view, const std::string& pressed,
                     const std::vector<int>& spectrum, double nowMs) {
    Drawn now;
    now.valid = true;
    now.power = view.power;
    now.popup = view.power ? popupIndex(view) : -1;
    for (const Button& b : buttons_) {
        now.buttons.push_back(buttonState(view, b.name, pressed, nowMs));
    }
    now.volume = view.power && !volumeFiles_.empty()
                     ? std::clamp(static_cast<int>(std::lround(view.volume / 10.0)), 0, 10)
                     : -1;
    now.lcd = view.power && view.lcdEnabled && !view.lcdHidden;
    now.eq = view.power && view.eqEnabled;
    now.cover = now.power && view.coverVisible && !cover_.empty() ? coverVersion_ : 0;
    now.levels = now.eq ? shownLevels(spectrum, nowMs) : std::vector<int>(columns_.size(), 0);
    renderLines(view, nowMs, now);
    renderPopup(view, nowMs, now);

    IRect dirty;
    if (!drawn_.valid || now.power != drawn_.power || now.popup != drawn_.popup) {
        dirty = canvas.bounds();
    } else if (now.popup >= 0) {
        if (now.popupText != drawn_.popupText) {
            dirty = popupRect(now.popup);
        }
    } else {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            if (now.buttons[i] != drawn_.buttons[i]) {
                dirty = dirty.unite(buttons_[i].rect);
            }
        }
        if (now.volume != drawn_.volume) {
            dirty = dirty.unite(volumeRect_);
        }
        if (now.lcd != drawn_.lcd) {
            dirty = dirty.unite(lineRects_[0]).unite(lineRects_[1]);
        } else if (now.lcd) {
            if (now.lineOne != drawn_.lineOne) {
                dirty = dirty.unite(lineRects_[0]);
            }
            if (now.lineTwo != drawn_.lineTwo) {
                dirty = dirty.unite(lineRects_[1]);
            }
        }
        if (now.cover != drawn_.cover) {
            dirty = dirty.unite(coverRect_);
        }
        if (now.eq != drawn_.eq) {
            dirty = dirty.unite(equalizerRect_);
        } else if (now.eq) {
            for (size_t c = 0; c < columns_.size(); ++c) {
                const int before = c < drawn_.levels.size() ? drawn_.levels[c] : 0;
                const int after = c < now.levels.size() ? now.levels[c] : 0;
                if (before != after && !columns_[c].empty()) {
                    const IRect& first = columns_[c].front();
                    const IRect& last = columns_[c].back();
                    dirty = dirty.unite({first.x, first.y, first.w, last.bottom() - first.y});
                }
            }
        }
    }
    if (!dirty.empty()) {
        repaint(canvas, dirty, now);
    }
    drawn_ = now;
    return dirty;
}

} // namespace fb2d
