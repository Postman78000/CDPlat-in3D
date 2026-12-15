#include "usb_face.h"

#include "usb/messages/messages.h"
#include "usb/surface/usb_style.h"

#include <algorithm>
#include <cmath>

namespace fb2d {

namespace {

constexpr double kBlinkTextMs = 500;   // temps qui clignote en pause : 1 Hz

int scaledInt(float value, float scale) { return static_cast<int>(std::lround(value * scale)); }

IRect scaledRect(const cdp3d::Rect& r, float scale) {
    return {scaledInt(r.x, scale), scaledInt(r.y, scale), scaledInt(r.w, scale), scaledInt(r.h, scale)};
}

uint8_t byteOf(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

cdp3d::Rgba colourOf(const cdp3d::Rgb& c, float shade, float alpha) {
    return {byteOf(c.r * shade), byteOf(c.g * shade), byteOf(c.b * shade), byteOf(alpha)};
}

// Décalage d'un texte trop long : pause, défilement, pause, retour (comme la façade 3D)
float scrollOffset(float overflow, double elapsedMs) {
    if (overflow <= 0) {
        return 0;
    }
    const usbsurf::UsbSceneStyle& style = usbsurf::usbStyle();
    const double travel = overflow / style.scrollSpeed * 1000.0;
    const double phase = std::fmod(elapsedMs, 2 * style.scrollPauseMs + travel);
    if (phase < style.scrollPauseMs) {
        return 0;
    }
    return static_cast<float>(std::min(phase - style.scrollPauseMs, travel) / 1000.0 * style.scrollSpeed);
}

} // namespace

double UsbFace::Scroll::elapsed(const std::string& value, double nowMs) {
    if (value != text) {
        text = value;
        since = nowMs;
    }
    return nowMs - since;
}

bool UsbFace::load(const AssetSet& assets, const usbsurf::FacadeLayout& layout, std::string& error) {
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
            cells_.rect = rectFrom(e["rect"]);
            cells_.litFile = e.value("image_allumee", "");
            for (const nlohmann::json& column : e["colonnes"]) {
                std::vector<IRect> cells;
                for (const nlohmann::json& cell : column["cellules"]) {
                    cells.push_back({column.value("x", 0), cell.value("y", 0), column.value("w", 0),
                                     cell.value("h", 0)});
                }
                cells_.columns.push_back(std::move(cells));
            }
        }
    }
    if (const usbsurf::Element* cover = layout_.first(usbsurf::Kind::Cover)) {
        coverRect_ = scaledRect(cover->rect, scale_);
    }
    shown_.assign(cells_.columns.size(), 0.0f);
    return true;
}

IRect UsbFace::buttonRect(const std::string& name) const {
    for (const Button& b : buttons_) {
        if (b.name == name) {
            return b.rect;
        }
    }
    return {};
}

std::string UsbFace::buttonState(const cdpusb::UsbView& view, const std::string& name) const {
    const cdpusb::ButtonView s = view.button(name);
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

void UsbFace::lineSpecs(const cdpusb::UsbView& view, const usbsurf::LcdFrame& frame, double nowMs,
                        std::vector<LineSpec>& lines, std::vector<BoxSpec>& boxes, bool& moving) {
    moving = false;
    lines.assign(kLines, LineSpec{});
    boxes.assign(kBoxes, BoxSpec{});
    const usbsurf::Element* lcdElement = layout_.first(usbsurf::Kind::Lcd);

    // Nom de la clé sur la plaque
    if (const usbsurf::Element* e = layout_.first(usbsurf::Kind::KeyName)) {
        std::string value;
        if (view.power) {
            value = view.hasKey ? cdpusb::message("plaque.cle", {{"nom", usbsurf::lcdText(view.keyName)}})
                                : cdpusb::message("plaque.aucune_cle");
        }
        const float pitch = 2.1f;
        while (value.size() > 4 && cdp3d::lcd::matrixWidth(value, pitch) > e->rect.w) {
            value.pop_back();
        }
        if (!value.empty()) {
            LineSpec& spec = lines[kKeyName];
            spec.text = value;
            spec.area = e->rect;
            spec.pitch = pitch;
            spec.x = 0;
            spec.error = false;
        }
    }
    // Voyant d'activité du panneau
    if (const usbsurf::Element* e = layout_.first(usbsurf::Kind::Led)) {
        float intensity = 0;
        switch (view.led) {
            case cdpusb::LedState::Steady: intensity = 1; break;
            case cdpusb::LedState::Error: intensity = 1; break;
            case cdpusb::LedState::Blink: {
                const double half = usbsurf::usbStyle().blinkLedMs;
                intensity = std::fmod(nowMs, 2 * half) < half ? 1.0f : 0.0f;
                moving = true;
                break;
            }
            case cdpusb::LedState::Off: break;
        }
        if (view.power && intensity > 0) {
            BoxSpec& box = boxes[kLed];
            const float r = std::max(e->radius, 3.0f);
            box.area = {e->center().x - r, e->center().y - r, 2 * r, 2 * r};
            box.fills.push_back({{0, 0, 2 * r, 2 * r}, 1.0f});
            box.error = view.led == cdpusb::LedState::Error;
            box.key = "led" + std::string(box.error ? "e" : "v");
        }
    }
    if (!frame.lit || !lcdElement) {
        return;
    }
    const cdp3d::Rect window = lcdElement->rect;
    const usbsurf::LcdLayout& lcd = layout_.lcd;
    const float inner = window.w - 2 * lcd.margin;
    const bool hideState = frame.blinkState && std::fmod(nowMs, 1000.0) >= kBlinkTextMs;
    moving = moving || frame.blinkState;

    const auto make = [&](int slot, float centerY, float pitch, float left, float width, const std::string& value,
                          bool right, Scroll* scroll, float opacity) {
        if (value.empty() || width <= 0) {
            return;
        }
        const std::string ascii = usbsurf::lcdText(value);
        const float full = cdp3d::lcd::matrixWidth(ascii, pitch);
        float offset = 0;
        if (scroll) {
            offset = scrollOffset(full - width, scroll->elapsed(ascii, nowMs));
            moving = moving || full > width;
        }
        LineSpec& spec = lines[static_cast<size_t>(slot)];
        spec.text = ascii;
        spec.area = {window.x + left, window.y + centerY - 3.5f * pitch - 1, width, 7 * pitch + 2};
        spec.pitch = pitch;
        spec.x = (full <= width ? (right ? width - full : 0.0f) : 0.0f) - offset;
        spec.opacity = opacity;
        spec.error = frame.error;
    };

    const float rightWidth = frame.stateRight.empty() ? 0 : inner * 0.38f;
    make(kState, lcd.state.y, lcd.state.dot, lcd.margin, inner - rightWidth, hideState ? std::string() : frame.stateLeft,
         false, nullptr, 0.9f);
    if (rightWidth > 0) {
        make(kRight, lcd.state.y, lcd.state.dot, lcd.margin + inner - rightWidth, rightWidth, frame.stateRight, true,
             nullptr, 0.8f);
    }
    if (frame.bottom == usbsurf::Bottom::Bar && !frame.text.empty()) {
        make(kText, lcd.text.y, lcd.text.dot, lcd.margin, inner, frame.text, false, nullptr, 1.0f);
    } else {
        if (frame.framed) {
            BoxSpec& box = boxes[kHighlight];
            box.area = {window.x + lcd.margin - 6, window.y + lcd.text.y - 3.5f * lcd.text.dot - 5, inner + 12,
                        7 * lcd.text.dot + 10};
            box.fills.push_back({{0, 0, box.area.w, box.area.h}, 0.16f});
            box.error = frame.error;
            box.key = "h" + std::string(frame.error ? "e" : "v");
        }
        make(kText, lcd.text.y, lcd.text.dot, lcd.margin, inner, frame.text, false, frame.scrolls ? &textScroll_ : nullptr,
             0.95f);
    }
    // Barres : progression, volume, ou bloc qui va et vient (balayage)
    const cdp3d::Rect zone{window.x + lcd.bottomZone.x, window.y + lcd.bottomZone.y, lcd.bottomZone.w, lcd.bottomZone.h};
    if (frame.bottom == usbsurf::Bottom::Progress || frame.bottom == usbsurf::Bottom::Bar ||
        frame.bottom == usbsurf::Bottom::ProgressIndeterminate) {
        BoxSpec& box = boxes[kBar];
        box.area = {zone.x, zone.y + zone.h / 2 - 5, zone.w, 10};
        box.fills.push_back({{0, 0, zone.w, 10}, 0.16f});
        std::string key = "b";
        if (frame.bottom == usbsurf::Bottom::ProgressIndeterminate) {
            const float block = zone.w * 0.22f;
            const float phase = static_cast<float>(std::fmod(nowMs, 1400.0) / 1400.0);
            const float x = (zone.w - block) * (0.5f - 0.5f * std::cos(phase * 6.2832f));
            const float quantized = std::round(x * 2) / 2;
            box.fills.push_back({{quantized, 0, block, 10}, 0.82f});
            key += "i" + std::to_string(static_cast<int>(quantized * 2));
            moving = true;
        } else {
            const float filled = zone.w * std::clamp(frame.fraction, 0.0f, 1.0f);
            if (filled >= 1) {
                box.fills.push_back({{0, 0, std::floor(filled), 10}, 0.82f});
            }
            key += std::to_string(static_cast<int>(std::floor(filled)));
        }
        box.error = frame.error;
        box.key = key;
    }
    // Voisines dans la liste
    float listY = zone.y + 12;
    int index = 0;
    for (const std::string& entry : frame.list) {
        if (index >= kListCount) {
            break;
        }
        make(kList + index, listY - window.y, 2.2f, lcd.margin, window.w - 2 * lcd.margin, entry, false, nullptr, 0.55f);
        listY += 22;
        ++index;
    }
    const float baseY = lcd.bottom.y;
    const float width = window.w - 2 * lcd.margin;
    make(kBottomLeft, baseY, lcd.bottom.dot, lcd.margin, width * 0.7f, frame.bottomLeft, false, nullptr, 0.8f);
    make(kBottomRight, baseY, lcd.bottom.dot, lcd.margin + width * 0.7f, width * 0.3f, frame.bottomRight, true,
         nullptr, 0.8f);
}

std::vector<int> UsbFace::spectrumLevels(const cdpusb::UsbView& view, bool shown, double nowMs) {
    const double elapsed = std::clamp(nowMs - levelsAt_, 0.0, 200.0);
    levelsAt_ = nowMs;
    std::vector<int> levels(cells_.columns.size(), 0);
    const float rows = static_cast<float>(std::max(1, layout_.lcd.rows));
    const float fall = usbsurf::usbStyle().spectrumFall * static_cast<float>(elapsed / 1000.0);
    for (size_t i = 0; i < levels.size(); ++i) {
        float target = 0;
        if (shown && !view.spectrum.empty()) {
            target = std::clamp(static_cast<float>(view.spectrum[i * view.spectrum.size() / levels.size()]), 0.0f, rows);
        }
        shown_[i] = shown ? std::max(target, shown_[i] - fall) : 0.0f;
        levels[i] = static_cast<int>(std::lround(shown_[i]));
    }
    return levels;
}

// Pochette : réduite à son cadre, proportions gardées, centrée, le reste transparent
void UsbFace::prepareCover(const cdpusb::UsbView& view) {
    if (view.coverRevision == coverRevision_) {
        return;
    }
    coverRevision_ = view.coverRevision;
    coverChanged_ = true;
    cover_ = Image();
    if (!view.cover || view.cover->width <= 0 || view.cover->height <= 0 || coverRect_.empty()) {
        return;
    }
    const cdpusb::CoverImage& source = *view.cover;
    const double fit = std::min(static_cast<double>(coverRect_.w) / source.width,
                                static_cast<double>(coverRect_.h) / source.height);
    const int w = std::max(1, static_cast<int>(std::lround(source.width * fit)));
    const int h = std::max(1, static_cast<int>(std::lround(source.height * fit)));
    cover_.resize(coverRect_.w, coverRect_.h);
    const int left = (coverRect_.w - w) / 2, top = (coverRect_.h - h) / 2;
    // Moyenne des pixels de la source couverts par chaque pixel de destination
    for (int y = 0; y < h; ++y) {
        const int y0 = static_cast<int>(static_cast<long long>(y) * source.height / h);
        const int y1 = std::max(y0 + 1, static_cast<int>(static_cast<long long>(y + 1) * source.height / h));
        for (int x = 0; x < w; ++x) {
            const int x0 = static_cast<int>(static_cast<long long>(x) * source.width / w);
            const int x1 = std::max(x0 + 1, static_cast<int>(static_cast<long long>(x + 1) * source.width / w));
            unsigned sum[4] = {0, 0, 0, 0};
            unsigned count = 0;
            for (int sy = y0; sy < y1 && sy < source.height; ++sy) {
                for (int sx = x0; sx < x1 && sx < source.width; ++sx) {
                    const uint8_t* p = source.rgba.data() + (static_cast<size_t>(sy) * source.width + sx) * 4;
                    for (int c = 0; c < 4; ++c) {
                        sum[c] += p[c];
                    }
                    ++count;
                }
            }
            uint8_t* out = cover_.at(left + x, top + y);
            for (int c = 0; c < 4; ++c) {
                out[c] = static_cast<uint8_t>(count ? sum[c] / count : 0);
            }
        }
    }
}

bool UsbFace::needsFrame(const cdpusb::UsbView& view) const {
    if (!view.power) {
        return false;
    }
    return moving_ || (view.screen == cdpusb::Screen::Playing && !view.paused) ||
           std::any_of(shown_.begin(), shown_.end(), [](float v) { return v > 0.01f; });
}

void UsbFace::repaint(Canvas& canvas, const IRect& area) {
    const Drawn& now = now_;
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
    if (now.cover && coverRect_.intersects(area)) {
        canvas.blend(cover_, coverRect_.x, coverRect_.y, area);
    }
    // Surbrillance et barres d'abord (sous le texte), puis le texte, puis le voyant
    for (const int b : {kHighlight, kBar}) {
        if (!now.boxes[static_cast<size_t>(b)].empty() && boxes_[b].rect.intersects(area)) {
            canvas.blend(boxes_[b].surface, boxes_[b].rect.x, boxes_[b].rect.y, area);
        }
    }
    if (!litFileEmpty() && cells_.rect.intersects(area)) {
        if (const auto lit = piece(cells_.litFile)) {
            for (size_t c = 0; c < cells_.columns.size(); ++c) {
                const int on = c < now.levels.size() ? now.levels[c] : 0;
                const std::vector<IRect>& column = cells_.columns[c];
                for (int r = 0; r < on && r < static_cast<int>(column.size()); ++r) {
                    const IRect part = column[column.size() - 1 - static_cast<size_t>(r)].intersect(area);
                    if (!part.empty()) {
                        canvas.copy(*lit, cells_.rect.x, cells_.rect.y, part);
                    }
                }
            }
        }
    }
    for (int i = 0; i < kLines; ++i) {
        if (!now.lines[static_cast<size_t>(i)].empty() && lines_[i].rect.intersects(area)) {
            canvas.blend(lines_[i].surface, lines_[i].rect.x, lines_[i].rect.y, area);
        }
    }
    if (!now.boxes[kLed].empty() && boxes_[kLed].rect.intersects(area)) {
        canvas.blend(boxes_[kLed].surface, boxes_[kLed].rect.x, boxes_[kLed].rect.y, area);
    }
}

IRect UsbFace::update(Canvas& canvas, const cdpusb::UsbView& view, double nowMs, const usbsurf::LcdFrame* forced) {
    Drawn now;
    now.valid = true;
    now.power = view.power;
    for (const Button& b : buttons_) {
        now.buttons.push_back(buttonState(view, b.name));
    }
    now.volume = view.power && !volumeFiles_.empty()
                     ? std::clamp(static_cast<int>(std::lround(view.volume / 10.0)), 0, 10)
                     : -1;
    const usbsurf::LcdFrame frame = forced && view.power ? *forced : usbsurf::lcdFrame(view);
    now.levels = spectrumLevels(view, view.power && frame.bottom == usbsurf::Bottom::Spectrum, nowMs);
    prepareCover(view);
    now.cover = view.power && !cover_.empty();

    std::vector<LineSpec> specs;
    std::vector<BoxSpec> boxes;
    bool moving = false;
    lineSpecs(view, frame, nowMs, specs, boxes, moving);
    moving_ = moving;
    const cdp3d::Rgb text = layout_.lcdColor;
    for (int i = 0; i < kLines; ++i) {
        const LineSpec& spec = specs[static_cast<size_t>(i)];
        Slot& slot = lines_[i];
        std::string key;
        if (!spec.text.empty()) {
            key = spec.text + '|' + std::to_string(static_cast<int>(std::lround(spec.x * 4))) + '|' +
                  std::to_string(static_cast<int>(std::lround(spec.opacity * 100))) + (spec.error ? "e" : "v");
        }
        now.lines.push_back(key);
        if (key.empty() || key == slot.key) {
            continue;
        }
        slot.key = key;
        slot.rect = scaledRect(spec.area, scale_);
        slot.surface.reset(spec.area.w, spec.area.h, scale_);
        const cdp3d::Rgb& c = spec.error ? layout_.error : text;
        if (i == kKeyName) {
            // Plaque : fond noir derrière le texte
            slot.surface.fillRect(0, 0, spec.area.w, spec.area.h, {6, 6, 9, 255});
            cdp3d::lcd::drawMatrix(slot.surface, spec.text, 0, (spec.area.h - 7 * spec.pitch) / 2, spec.pitch,
                                   {byteOf(c.r), byteOf(c.g), byteOf(c.b), 255});
        } else {
            cdp3d::lcd::drawMatrix(slot.surface, spec.text, spec.x, 1, spec.pitch,
                                   {byteOf(c.r), byteOf(c.g), byteOf(c.b), byteOf(spec.opacity)});
        }
    }
    for (int i = 0; i < kBoxes; ++i) {
        const BoxSpec& spec = boxes[static_cast<size_t>(i)];
        Slot& slot = boxes_[i];
        now.boxes.push_back(spec.fills.empty() ? std::string() : spec.key);
        if (spec.fills.empty() || spec.key == slot.key) {
            continue;
        }
        slot.key = spec.key;
        slot.rect = scaledRect(spec.area, scale_);
        slot.surface.reset(spec.area.w, spec.area.h, scale_);
        const cdp3d::Rgb& c = i == kLed ? (spec.error ? layout_.error : cdp3d::Rgb{0.20f, 0.90f, 0.38f})
                                        : (spec.error ? layout_.error : text);
        for (const auto& [rect, shade] : spec.fills) {
            if (i == kHighlight) {
                slot.surface.fillRect(rect.x, rect.y, rect.w, rect.h, colourOf(c, 1.0f, shade));
            } else if (i == kLed) {
                slot.surface.fillRect(rect.x, rect.y, rect.w, rect.h, colourOf(c, 1.0f, 1.0f), rect.w / 2);
            } else {
                slot.surface.fillRect(rect.x, rect.y, rect.w, rect.h, colourOf(c, shade, 1.0f));
            }
        }
    }

    IRect dirty;
    if (!drawn_.valid || now.power != drawn_.power) {
        dirty = canvas.bounds();
    } else {
        for (size_t i = 0; i < buttons_.size(); ++i) {
            if (now.buttons[i] != drawn_.buttons[i]) {
                dirty = dirty.unite(buttons_[i].rect);
            }
        }
        if (now.volume != drawn_.volume) {
            dirty = dirty.unite(volumeRect_);
        }
        if (now.cover != drawn_.cover || (now.cover && coverChanged_)) {
            dirty = dirty.unite(coverRect_);
        }
        for (int i = 0; i < kLines; ++i) {
            if (now.lines[static_cast<size_t>(i)] != drawn_.lines[static_cast<size_t>(i)]) {
                dirty = dirty.unite(lines_[i].rect);
                // L'ancienne place d'une ligne qui a bougé ou disparu : sa zone précédente
                dirty = dirty.unite(previousLine_[i]);
            }
        }
        for (int i = 0; i < kBoxes; ++i) {
            if (now.boxes[static_cast<size_t>(i)] != drawn_.boxes[static_cast<size_t>(i)]) {
                dirty = dirty.unite(boxes_[i].rect).unite(previousBox_[i]);
            }
        }
        for (size_t c = 0; c < cells_.columns.size(); ++c) {
            const int before = c < drawn_.levels.size() ? drawn_.levels[c] : 0;
            const int after = c < now.levels.size() ? now.levels[c] : 0;
            const std::vector<IRect>& column = cells_.columns[c];
            if (before != after && !column.empty()) {
                dirty = dirty.unite({column.front().x, column.front().y, column.front().w,
                                     column.back().bottom() - column.front().y});
            }
        }
    }
    coverChanged_ = false;
    now_ = now;
    if (!dirty.empty()) {
        repaint(canvas, dirty);
    }
    for (int i = 0; i < kLines; ++i) {
        previousLine_[i] = now.lines[static_cast<size_t>(i)].empty() ? IRect{} : lines_[i].rect;
    }
    for (int i = 0; i < kBoxes; ++i) {
        previousBox_[i] = now.boxes[static_cast<size_t>(i)].empty() ? IRect{} : boxes_[i].rect;
    }
    drawn_ = now;
    return dirty;
}

} // namespace fb2d
