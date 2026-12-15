#include "tuner_view.h"

#include "radio/surface/radio_style.h"

#include <algorithm>
#include <cmath>

namespace fb2d {

namespace {

int scaled(float value, float scale) { return static_cast<int>(std::lround(value * scale)); }

IRect scaledRect(const cdp3d::Rect& r, float scale) {
    return {scaled(r.x, scale), scaled(r.y, scale), scaled(r.w, scale), scaled(r.h, scale)};
}

uint8_t byteOf(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

// Décalage d'un texte trop long : pause, défilement, pause, retour (comme la façade 3D)
float scrollOffset(float overflow, double elapsedMs) {
    if (overflow <= 0) {
        return 0;
    }
    const radio3d::RadioSceneStyle& style = radio3d::radioStyle();
    const double travel = overflow / style.scrollSpeed * 1000.0;
    const double phase = std::fmod(elapsedMs, 2 * style.scrollPauseMs + travel);
    if (phase < style.scrollPauseMs) {
        return 0;
    }
    return static_cast<float>(std::min(phase - style.scrollPauseMs, travel) / 1000.0 * style.scrollSpeed);
}

} // namespace

double TunerView::Scroll::elapsed(const std::string& value, double nowMs) {
    if (value != text) {
        text = value;
        since = nowMs;
    }
    return nowMs - since;
}

bool TunerView::load(const AssetSet& assets, const radio3d::FacadeLayout& layout, std::string& error) {
    assets_ = &assets;
    layout_ = layout;
    scale_ = assets.scale();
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
    const char* popupNames[] = {"popup_pays", "popup_recherche", "popup_decodeur"};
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
        } else if (type == "vumetre" || type == "cadran") {
            Needle n;
            n.name = e.value("nom", "");
            n.vu = type == "vumetre";
            const radio3d::Element* element = layout_.find(n.name);
            n.right = element && element->role == "droite";
            for (const nlohmann::json& image : e["images"]) {
                NeedleImage item;
                item.value = image.value("valeur", 0.0);
                item.file = image.value("fichier", "");
                item.rect = rectFrom(image["rect"]);
                n.box = n.box.unite(item.rect);
                n.images.push_back(std::move(item));
            }
            needles_.push_back(std::move(n));
        } else if (type == "cellules") {
            CellSet set;
            set.name = e.value("nom", "");
            set.spectrum = set.name == "analyseur";
            set.rect = rectFrom(e["rect"]);
            set.litFile = e.value("image_allumee", "");
            for (const nlohmann::json& column : e["colonnes"]) {
                std::vector<IRect> cells;
                for (const nlohmann::json& cell : column["cellules"]) {
                    cells.push_back({column.value("x", 0), cell.value("y", 0), column.value("w", 0),
                                     cell.value("h", 0)});
                }
                set.columns.push_back(std::move(cells));
            }
            shown_.emplace_back(set.columns.size(), 0.0f);
            cells_.push_back(std::move(set));
        } else if (type == "popup") {
            for (int i = 0; i < 3; ++i) {
                if (e.value("nom", "") == popupNames[i]) {
                    popupFiles_[static_cast<size_t>(i)] = e.value("fichier", "");
                }
            }
        }
    }
    return true;
}

IRect TunerView::buttonRect(const std::string& name) const {
    for (const Button& b : buttons_) {
        if (b.name == name) {
            return b.rect;
        }
    }
    return {};
}

std::string TunerView::buttonState(const webradio::RadioView& view, const std::string& name) const {
    const webradio::ButtonView s = view.button(name);
    if (!view.power) {
        return s.pressed ? "enfonce" : "";
    }
    if (s.pressed) {
        return "enfonce";
    }
    if (!s.enabled) {
        return "desactive";
    }
    return s.on ? "on" : "eteint";
}

int TunerView::popupIndex(const webradio::RadioView& view) const {
    if (!view.power) {
        return -1;
    }
    if (view.search.visible) {
        return 1;
    }
    if (view.countries.visible) {
        return 0;
    }
    return view.decoder.visible ? 2 : -1;
}

int TunerView::needleIndex(const Needle& needle, const webradio::RadioView& view) const {
    if (!view.power || needle.images.empty()) {
        return -1;
    }
    const double value = needle.vu ? (needle.right ? view.vuRightDb : view.vuLeftDb) : view.dialPosition;
    const double step = needle.vu ? 1.0 : 0.05;
    int best = -1;
    double gap = step / 2 + 1e-6;
    for (size_t i = 0; i < needle.images.size(); ++i) {
        const double d = std::fabs(needle.images[i].value - value);
        if (d < gap) {
            gap = d;
            best = static_cast<int>(i);
        }
    }
    return best;
}

std::vector<TunerView::LineSpec> TunerView::lineSpecs(const webradio::RadioView& view, double nowMs,
                                                      bool& moving) {
    moving = false;
    std::vector<LineSpec> specs(kLines);
    const radio3d::Element* lcdElement = layout_.first(radio3d::Kind::Lcd);
    if (!view.power || !lcdElement) {
        return specs;
    }
    const cdp3d::Rect window = lcdElement->rect;
    const radio3d::LcdLayout& lcd = layout_.lcd;
    const radio3d::LcdContent content = radio3d::lcdContent(view, layout_);
    const float inner = window.w - 2 * lcd.margin;

    // Une ligne à matrice de points, placée comme dans la façade 3D (RadioRenderer::line)
    const auto make = [&](int slot, float centerY, float pitch, float left, float width, const std::string& value,
                          radio3d::Align align, Scroll* scroll, float opacity) {
        if (value.empty() || width <= 0) {
            return;
        }
        const std::string ascii = radio3d::lcdText(value);
        const float full = cdp3d::lcd::matrixWidth(ascii, pitch);
        float offset = 0;
        if (scroll) {
            offset = scrollOffset(full - width, scroll->elapsed(ascii, nowMs));
            moving = moving || full > width;
        }
        float x = 0;
        if (full <= width) {
            x = align == radio3d::Align::Right    ? width - full
                : align == radio3d::Align::Center ? (width - full) / 2
                                                  : 0;
        }
        LineSpec& spec = specs[static_cast<size_t>(slot)];
        spec.text = ascii;
        spec.area = {window.x + left, window.y + centerY - 3.5f * pitch - 1, width, 7 * pitch + 2};
        spec.pitch = pitch;
        spec.x = x - offset;
        spec.opacity = opacity;
    };

    if (!content.message.empty()) {
        make(0, lcd.state, lcd.stateDot, lcd.margin, inner, content.message, radio3d::Align::Left, nullptr, 1.0f);
    } else {
        // Le format garde au moins 40 % de la ligne, davantage si son texte est plus long
        const float formatWidth =
            std::clamp(cdp3d::lcd::matrixWidth(radio3d::lcdText(content.stateRight), lcd.stateDot) + 4,
                       inner * 0.4f, inner * 0.6f);
        make(0, lcd.state, lcd.stateDot, lcd.margin, inner - formatWidth, content.stateLeft, radio3d::Align::Left,
             nullptr, 0.85f);
        make(1, lcd.state, lcd.stateDot, lcd.margin + inner - formatWidth, formatWidth, content.stateRight,
             radio3d::Align::Right, nullptr, 0.85f);
        make(2, lcd.state, lcd.stateDot, window.w / 2 - 90, 180, content.stateCenter, radio3d::Align::Center,
             nullptr, 0.7f);
    }
    const float textLeft = lcd.textLeft > 0 ? lcd.textLeft : lcd.margin;
    const float textWidth = window.w - textLeft - lcd.margin;
    make(3, lcd.name, lcd.nameDot, textLeft, textWidth, view.station, radio3d::Align::Left, &nameScroll_, 1.0f);
    if (lcd.title2 >= 0) {
        // Titre sur deux lignes : la première coupée entre deux mots, la seconde défile si besoin
        const std::string ascii = radio3d::lcdText(view.title);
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
        make(4, lcd.title, lcd.titleDot, textLeft, textWidth, first, radio3d::Align::Left, nullptr, 0.92f);
        make(5, lcd.title2, lcd.titleDot, textLeft, textWidth, second, radio3d::Align::Left, &titleScroll_, 0.92f);
    } else {
        make(4, lcd.title, lcd.titleDot, textLeft, textWidth, view.title, radio3d::Align::Left, &titleScroll_, 0.92f);
    }
    if (lcd.details >= 0) {
        make(6, lcd.details, lcd.detailsDot, lcd.textLeft > 0 ? lcd.textLeft : lcd.margin,
             lcd.textLeft > 0 ? window.w - lcd.textLeft - lcd.margin : inner * 0.8f, view.details,
             radio3d::Align::Left, nullptr, 0.7f);
    }
    return specs;
}

std::vector<std::vector<int>> TunerView::cellLevels(const webradio::RadioView& view, double nowMs) {
    const double elapsed = std::clamp(nowMs - levelsAt_, 0.0, 200.0);
    levelsAt_ = nowMs;
    std::vector<std::vector<int>> result;
    for (size_t s = 0; s < cells_.size(); ++s) {
        const CellSet& set = cells_[s];
        std::vector<int> lit(set.columns.size(), 0);
        if (view.power && set.spectrum) {
            const float rows = static_cast<float>(layout_.lcd.rows);
            const float fall = radio3d::radioStyle().equalizerFall * static_cast<float>(elapsed / 1000.0);
            for (size_t c = 0; c < lit.size(); ++c) {
                const float target =
                    c < view.spectrum.size() ? std::clamp(static_cast<float>(view.spectrum[c]), 0.0f, rows) : 0.0f;
                shown_[s][c] = std::max(target, shown_[s][c] - fall);
                lit[c] = static_cast<int>(std::lround(shown_[s][c]));
            }
        } else if (view.power) {
            const int count = static_cast<int>(std::lround(static_cast<double>(lit.size()) * view.quality));
            for (int c = 0; c < count && c < static_cast<int>(lit.size()); ++c) {
                lit[static_cast<size_t>(c)] = static_cast<int>(set.columns[static_cast<size_t>(c)].size());
            }
        } else {
            std::fill(shown_[s].begin(), shown_[s].end(), 0.0f);
        }
        result.push_back(std::move(lit));
    }
    return result;
}

bool TunerView::needsFrame(const webradio::RadioView& view) const {
    return view.power && (moving_ || view.state != webradio::StreamState::Stopped);
}

void TunerView::repaint(Canvas& canvas, const IRect& area, const Drawn& now) {
    if (now.popup >= 0) {
        const std::shared_ptr<const Image> popup = piece(popupFiles_[static_cast<size_t>(now.popup)]);
        canvas.copy(popup ? *popup : *background_, 0, 0, area);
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
    for (size_t i = 0; i < needles_.size(); ++i) {
        const int index = now.needles[i];
        if (index < 0) {
            continue;
        }
        const NeedleImage& item = needles_[i].images[static_cast<size_t>(index)];
        if (item.rect.intersects(area)) {
            if (const auto image = piece(item.file)) {
                canvas.copy(*image, item.rect.x, item.rect.y, area);
            }
        }
    }
    for (int i = 0; i < kLines; ++i) {
        if (!now.lines[static_cast<size_t>(i)].empty() && slots_[i].rect.intersects(area)) {
            canvas.blend(slots_[i].surface, slots_[i].rect.x, slots_[i].rect.y, area);
        }
    }
    for (size_t s = 0; s < cells_.size(); ++s) {
        const CellSet& set = cells_[s];
        if (set.litFile.empty() || !set.rect.intersects(area)) {
            continue;
        }
        const auto lit = piece(set.litFile);
        if (!lit) {
            continue;
        }
        for (size_t c = 0; c < set.columns.size(); ++c) {
            const int on = c < now.cells[s].size() ? now.cells[s][c] : 0;
            const std::vector<IRect>& cells = set.columns[c];
            for (int r = 0; r < on && r < static_cast<int>(cells.size()); ++r) {
                // L'analyseur s'allume du bas vers le haut ; une barre de signal s'allume entière
                const IRect& cell = set.spectrum ? cells[cells.size() - 1 - static_cast<size_t>(r)]
                                                 : cells[static_cast<size_t>(r)];
                const IRect part = cell.intersect(area);
                if (!part.empty()) {
                    canvas.copy(*lit, set.rect.x, set.rect.y, part);
                }
            }
        }
    }
}

IRect TunerView::update(Canvas& canvas, const webradio::RadioView& view, double nowMs) {
    Drawn now;
    now.valid = true;
    now.power = view.power;
    now.popup = popupIndex(view);
    for (const Button& b : buttons_) {
        now.buttons.push_back(buttonState(view, b.name));
    }
    now.volume = view.power && !volumeFiles_.empty()
                     ? std::clamp(static_cast<int>(std::lround(view.volume / 10.0)), 0, 10)
                     : -1;
    for (const Needle& n : needles_) {
        now.needles.push_back(needleIndex(n, view));
    }
    now.cells = cellLevels(view, nowMs);

    // Texte : une surface par ligne, refaite quand son contenu ou son décalage change
    bool moving = false;
    const std::vector<LineSpec> specs = lineSpecs(view, nowMs, moving);
    moving_ = moving;
    const cdp3d::Rgb lcdColor = layout_.lcdColor;
    for (int i = 0; i < kLines; ++i) {
        const LineSpec& spec = specs[static_cast<size_t>(i)];
        Slot& slot = slots_[i];
        std::string key;
        if (!spec.text.empty()) {
            key = spec.text + '|' + std::to_string(static_cast<int>(std::lround(spec.x * 4))) + '|' +
                  std::to_string(static_cast<int>(std::lround(spec.opacity * 100)));
        }
        now.lines.push_back(key);
        if (key.empty() || key == slot.key) {
            continue;
        }
        slot.key = key;
        slot.rect = scaledRect(spec.area, scale_);
        slot.surface.reset(spec.area.w, spec.area.h, scale_);
        cdp3d::lcd::drawMatrix(slot.surface, spec.text, spec.x, 1, spec.pitch,
                               {byteOf(lcdColor.r), byteOf(lcdColor.g), byteOf(lcdColor.b), byteOf(spec.opacity)});
    }

    IRect dirty;
    if (!drawn_.valid || now.power != drawn_.power || now.popup != drawn_.popup) {
        dirty = canvas.bounds();
    } else if (now.popup < 0) {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            if (now.buttons[i] != drawn_.buttons[i]) {
                dirty = dirty.unite(buttons_[i].rect);
            }
        }
        if (now.volume != drawn_.volume) {
            dirty = dirty.unite(volumeRect_);
        }
        for (size_t i = 0; i < needles_.size(); ++i) {
            if (now.needles[i] != drawn_.needles[i]) {
                dirty = dirty.unite(needles_[i].box);
            }
        }
        for (int i = 0; i < kLines; ++i) {
            if (now.lines[static_cast<size_t>(i)] != drawn_.lines[static_cast<size_t>(i)]) {
                dirty = dirty.unite(slots_[i].rect);
            }
        }
        for (size_t s = 0; s < cells_.size(); ++s) {
            for (size_t c = 0; c < cells_[s].columns.size(); ++c) {
                const int before = c < drawn_.cells[s].size() ? drawn_.cells[s][c] : 0;
                const int after = c < now.cells[s].size() ? now.cells[s][c] : 0;
                const std::vector<IRect>& cells = cells_[s].columns[c];
                if (before != after && !cells.empty()) {
                    dirty = dirty.unite({cells.front().x, cells.front().y, cells.front().w,
                                         cells.back().bottom() - cells.front().y});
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
