#include "view.h"

#include "dot_font.h"

#include "path.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <tuple>

namespace cdpstyle {

namespace {
constexpr double kPressShown = 0.15;     // durée minimale d'un appui à l'écran, en secondes
}
namespace {

constexpr const char* kPage = "memoires.page";    // flèches de la grille, internes au dessin

// Parallélogramme : le haut est décalé vers la droite
std::vector<Point> slanted(const Box& b, float skew) {
    const float k = std::min(skew, b.w / 2);
    return {{b.x + k, b.y}, {b.x + b.w, b.y}, {b.x + b.w - k, b.y + b.h}, {b.x, b.y + b.h}};
}

// Majuscules des lettres latines courantes d'un texte UTF-8, accents compris
std::string upperCase(std::string text) {
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c >= 'a' && c <= 'z') {
            text[i] = static_cast<char>(c - 0x20);
        } else if (c == 0xC3 && i + 1 < text.size()) {
            const auto next = static_cast<unsigned char>(text[++i]);
            if (next >= 0xA0 && next <= 0xBE && next != 0xB7) {
                text[i] = static_cast<char>(next - 0x20);
            }
        }
    }
    return text;
}

// Rectangle aux quatre pans coupés
std::vector<Point> octagon(const Box& b, float cut) {
    const float c = std::min({cut, b.w / 2, b.h / 2});
    return {{b.x + c, b.y}, {b.x + b.w - c, b.y}, {b.x + b.w, b.y + c}, {b.x + b.w, b.y + b.h - c},
            {b.x + b.w - c, b.y + b.h}, {b.x + c, b.y + b.h}, {b.x, b.y + b.h - c}, {b.x, b.y + c}};
}

std::string romanNumber(long value) {
    constexpr std::pair<int, const char*> kSigns[] = {{1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"},
        {100, "C"}, {90, "XC"}, {50, "L"}, {40, "XL"}, {10, "X"}, {9, "IX"}, {5, "V"}, {4, "IV"}, {1, "I"}};
    std::string out;
    for (const auto& [step, sign] : kSigns) {
        for (; value >= step && value < 4000; value -= step) {
            out += sign;
        }
    }
    return out.empty() ? std::to_string(value) : out;
}

// Zones à redessiner : celles des tracés apparus ou disparus, regroupées quand elles se touchent
std::vector<IRect> changedAreas(std::vector<DrawOp> before, std::vector<DrawOp> after) {
    auto less = [](const DrawOp& a, const DrawOp& b) {
        return std::tie(a.hash, a.area.x, a.area.y, a.area.w, a.area.h) <
               std::tie(b.hash, b.area.x, b.area.y, b.area.w, b.area.h);
    };
    std::sort(before.begin(), before.end(), less);
    std::sort(after.begin(), after.end(), less);
    std::vector<DrawOp> changed;
    std::set_symmetric_difference(before.begin(), before.end(), after.begin(), after.end(),
                                  std::back_inserter(changed), less);
    std::vector<IRect> areas;
    auto size = [](const IRect& r) { return static_cast<long long>(r.w) * r.h; };
    for (const DrawOp& op : changed) {
        IRect added = op.area;
        // Absorbe les zones voisines tant que la réunion ne coûte guère plus que les deux
        for (size_t i = 0; i < areas.size();) {
            const IRect joined = added.unite(areas[i]);
            if (size(joined) <= size(added) + size(areas[i]) + 4096) {
                added = joined;
                areas.erase(areas.begin() + static_cast<std::ptrdiff_t>(i));
                i = 0;
            } else {
                ++i;
            }
        }
        areas.push_back(added);
    }
    return areas;
}

// « Saturday Night Fever » : SNF. Trois mots au plus
std::string initials(const std::string& name) {
    std::string result;
    int count = 0;
    bool start = true;
    for (size_t i = 0; i < name.size() && count < 3; ++i) {
        if (name[i] == ' ') {
            start = true;
        } else if (start) {
            size_t end = i + 1;     // caractère UTF-8 entier
            while (end < name.size() && (static_cast<unsigned char>(name[end]) & 0xC0) == 0x80) {
                ++end;
            }
            std::string letter = name.substr(i, end - i);
            if (letter.size() == 1) {
                letter[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(letter[0])));
            }
            result += letter;
            ++count;
            start = false;
        }
    }
    return result;
}

} // namespace

void View::resize(int width, int height) {
    const bool portrait = height > width;
    const float w = portrait ? style_.portraitW : style_.landscapeW;
    const float h = portrait ? style_.portraitH : style_.landscapeH;
    root_ = portrait ? &style_.portrait : &style_.landscape;
    // Sans déformation : l'espace en trop va aux boîtes extensibles
    scale_ = w > 0 && h > 0 ? std::min(width / w, height / h) : 1;
    width_ = width / scale_;
    height_ = height / scale_;
    zones_.clear();
    held_.reset();
    flash_.reset();
    drawn_.clear();
}

Box View::scaled(const Box& b) const {
    return {b.x * scale_, b.y * scale_, b.w * scale_, b.h * scale_};
}

TextStyle View::textStyle(const Node& node, float scale) const {
    const auto font = style_.fonts.find(node.font);
    return {font == style_.fonts.end() ? nullptr : font->second.get(), node.size * scale, node.spacing * scale,
            node.color};
}

std::string View::format(const std::string& pattern, const ScreenState& state) const {
    if (!pattern.empty() && pattern[0] == '@') {
        if (style_.texts.empty()) {
            return {};
        }
        const auto language = style_.texts.find(language_);
        const auto& table = language != style_.texts.end() ? language->second : style_.texts.begin()->second;
        const auto text = table.find(pattern.substr(1));
        return text == table.end() ? std::string() : format(text->second, state);
    }
    std::string result, optional;
    bool inOptional = false, missing = false;
    for (size_t i = 0; i < pattern.size(); ++i) {
        std::string& out = inOptional ? optional : result;
        const char c = pattern[i];
        if (c == '[') {
            inOptional = true;
            missing = false;
            optional.clear();
        } else if (c == ']' && inOptional) {
            inOptional = false;
            if (!missing) {
                result += optional;
            }
        } else if (c == '{') {
            const size_t close = pattern.find('}', i);
            std::string name = pattern.substr(i + 1, close - i - 1);
            size_t digits = 0;
            bool roman = false;
            if (const size_t colon = name.find(':'); colon != std::string::npos) {
                roman = name.compare(colon + 1, std::string::npos, "romain") == 0;
                digits = roman ? 0 : static_cast<size_t>(std::stoi(name.substr(colon + 1)));
                name.resize(colon);
            }
            if (!state.has(name)) {
                // Rien n'est inventé : sans la donnée, le segment (ou tout le texte) disparaît
                if (!inOptional) {
                    return {};
                }
                missing = true;
            } else if (const FieldSpec* field = findField(name); field && field->type == FieldType::Number) {
                std::string number = roman ? romanNumber(std::lround(state.number(name)))
                                           : std::to_string(std::lround(state.number(name)));
                if (number.size() < digits) {
                    number.insert(0, digits - number.size(), '0');
                }
                out += number;
            } else {
                out += state.text(name);
            }
            i = close;
        } else {
            out += c;
        }
    }
    return result;
}

bool View::matches(const std::string& condition, const ScreenState& state) const {
    std::string field, value;
    bool negated = false;
    parseCondition(condition, field, value, negated);
    bool result = false;
    if (field == "pochette") {
        result = !state.cover.empty();
    } else if (!value.empty()) {
        result = state.text(field) == value;
    } else {
        result = state.flag(field) || !state.text(field).empty() || state.number(field) != 0;
    }
    return result != negated;
}

bool View::visible(const Node& node, const ScreenState& state) const {
    if (!disc_ && node.command == "source.cd") {
        return false;
    }
    return node.condition.empty() || matches(node.condition, state);
}

float View::preferred(const Node& node, const ScreenState& state, bool horizontal) const {
    const float fixed = horizontal ? node.width : node.height;
    if (fixed >= 0) {
        return fixed;
    }
    const float padding = horizontal ? node.pad[1] + node.pad[3] : node.pad[0] + node.pad[2];
    switch (node.type) {
        case NodeType::Text:
            return (horizontal ? std::ceil(textWidth(textStyle(node, 1), format(node.text, state)))
                               : node.size * node.line) + padding;
        case NodeType::Row:
        case NodeType::Column:
        case NodeType::Stack:
        case NodeType::Box: {
            const bool along = (node.type == NodeType::Row && horizontal) ||
                               (node.type == NodeType::Column && !horizontal);
            float total = 0;
            int shown = 0;
            for (const Node& child : node.children) {
                if (!visible(child, state) || child.absolute) {
                    continue;
                }
                const float size = preferred(child, state, horizontal);
                total = along ? total + size : std::max(total, size);
                ++shown;
            }
            return total + (along && shown > 1 ? node.gap * (shown - 1) : 0) + padding;
        }
        case NodeType::List:
            return (horizontal ? 0 : node.count * node.size) + padding;     // « corps » : hauteur d'une ligne
        default:
            return padding;
    }
}

void View::children(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active) {
    const Box inner{box.x + node.pad[3], box.y + node.pad[0], box.w - node.pad[1] - node.pad[3],
                    box.h - node.pad[0] - node.pad[2]};
    if (node.type != NodeType::Row && node.type != NodeType::Column) {
        for (const Node& child : node.children) {
            if (!visible(child, state)) {
                continue;
            }
            Box place = inner;
            if (child.absolute) {
                place = {box.x + child.atX, box.y + child.atY, preferred(child, state, true),
                         preferred(child, state, false)};
            }
            paint(canvas, child, place, state, active);
        }
        return;
    }
    const bool row = node.type == NodeType::Row;
    std::vector<const Node*> shown;
    std::vector<float> sizes;
    float used = 0, grow = 0, spread = 0;
    for (const Node& child : node.children) {
        if (!visible(child, state)) {
            continue;
        }
        shown.push_back(&child);
        sizes.push_back(child.flex > 0 ? 0 : preferred(child, state, row));
        used += sizes.back();
        grow += child.flex;
        spread += child.extra;
    }
    if (shown.empty()) {
        return;
    }
    float free = (row ? inner.w : inner.h) - used - node.gap * (shown.size() - 1);
    if (grow == 0 && spread > 0 && free > 0) {
        for (size_t i = 0; i < shown.size(); ++i) {
            sizes[i] += free * shown[i]->extra / spread;
        }
        free = 0;
    }
    float position = row ? inner.x : inner.y;
    float gap = node.gap;
    if (grow == 0) {
        if (node.justify == "centre") {
            position += free / 2;
        } else if (node.justify == "fin") {
            position += free;
        } else if (node.justify == "entre" && shown.size() > 1) {
            gap += free / (shown.size() - 1);
        }
    }
    for (size_t i = 0; i < shown.size(); ++i) {
        const Node& child = *shown[i];
        const float size = child.flex > 0 ? std::max(0.0f, free * child.flex / grow) : sizes[i];
        const float available = row ? inner.h : inner.w;
        float cross = row ? child.height : child.width;
        if (cross < 0) {
            cross = node.align == "etire" ? available : preferred(child, state, !row);
        }
        const float offset = node.align == "centre" ? (available - cross) / 2
                             : node.align == "fin" ? available - cross : 0;
        const Box place = row ? Box{position, inner.y + offset, size, cross}
                              : Box{inner.x + offset, position, cross, size};
        paint(canvas, child, place, state, active);
        position += size + gap;
    }
}

void View::paint(Canvas& canvas, const Node& node, Box box, const ScreenState& state, bool active) {
    bool pressed = false;
    const bool behind = !spectrum_ && lit_ && !state.cover.empty();
    // Sans spectre, les emplacements restent : la mise en page ne bouge pas
    if (!spectrum_ && (node.type == NodeType::Spectrum || node.spectrumFrame || (behind && node.coverHidden))) {
        return;
    }
    if (!node.activeCondition.empty()) {
        active = matches(node.activeCondition, state);
    } else if (!node.command.empty()) {
        active = state.command(node.command).active;
    }
    // Appareil éteint : plus un voyant, sauf sur le choix de la source
    if (!lit_ && (!node.command.empty() || !node.activeCondition.empty()) && node.command.rfind("source.", 0) != 0) {
        active = false;
    }
    if (!node.command.empty() && node.type != NodeType::List) {
        const Zone* shown = shownPress();
        pressed = shown && shown->node == &node;
        zones_.push_back({&node, scaled(box), node.value, node.command, {}});
        if (pressed) {
            box.y += node.pressedOffset;
        }
    }
    const float s = scale_;
    const Box screen = scaled(box);
    const auto& shadows = pressed && node.pressedOffset > 0 ? node.pressedShadows : node.shadows;
    // La première ombre est au-dessus, comme en CSS
    auto cast = [&](bool inset) {
        for (auto it = shadows.rbegin(); it != shadows.rend(); ++it) {
            if (it->inset == inset) {
                canvas.shadow(screen, {it->x * s, it->y * s, it->blur * s, it->spread * s, it->color, inset},
                              node.radius * s);
            }
        }
    };
    cast(false);
    if (node.hasFill || (active && node.hasActiveFill && node.type != NodeType::Slider)) {
        if (node.tint && lit_ && !state.cover.empty()) {
            Paint tinted = node.fill;
            tinted.stops.front().color = coverTint(state.cover);
            canvas.fill(screen, tinted, node.radius * s);
        } else if (node.cut > 0 || node.skew > 0) {
            canvas.polygon(node.skew > 0 ? slanted(screen, node.skew * s) : octagon(screen, node.cut * s),
                           active && node.hasActiveFill ? node.activeFill : node.fill);
        } else {
            canvas.fill(screen, active && node.hasActiveFill ? node.activeFill : node.fill, node.radius * s);
        }
    }
    if (node.border > 0 && (node.cut > 0 || node.skew > 0)) {
        const std::vector<Point> corners =
            node.skew > 0 ? slanted(screen, node.skew * s) : octagon(screen, node.cut * s);
        for (size_t i = 0; i < corners.size(); ++i) {
            canvas.line(corners[i], corners[(i + 1) % corners.size()], node.border * s, node.borderColor);
        }
    } else if (node.border > 0) {
        canvas.stroke(screen, Paint::solid(node.borderColor), node.border * s, node.radius * s);
    }
    if (node.stripePeriod > 0 && node.stripesCrossed) {
        weave(canvas, node, scaled(box));
    } else if (node.stripePeriod > 0) {
        for (float y = 0; y < screen.h; y += node.stripePeriod * s) {
            canvas.fill({screen.x, screen.y + y, screen.w, node.stripes * s}, Paint::solid(node.stripeColor));
        }
    }
    cast(true);
    if (node.display && !lit_) {
        return;
    }
    const bool outer = overCover_;
    if (behind && node.backdrop) {
        backdrop(canvas, node, screen, state.cover);
        // Seul un voile sombre appelle un contour autour des écritures
        overCover_ = node.veil.r + node.veil.g + node.veil.b < 200;
    }
    leaf(canvas, node, box, state, active);
    children(canvas, node, box, state, active);
    overCover_ = outer;
    // Par-dessus le contenu. Les curseurs montrent déjà le doigt par leur position
    if (pressed && node.type != NodeType::Slider && node.type != NodeType::Needle) {
        pressMark(canvas, box, node.radius, node.cut, node.skew);
    }
}

namespace {
// Encre éclaircie vers le blanc, pour les écritures posées sur la pochette assombrie
Color whitened(Color color) {
    for (uint8_t* part : {&color.r, &color.g, &color.b}) {
        *part = static_cast<uint8_t>(*part + (255 - *part) * 35 / 100);
    }
    return color;
}
} // namespace

void View::leaf(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active) {
    const float s = scale_;
    const Box screen = scaled(box);
    const Color color = active && node.hasActiveColor ? node.activeColor : node.color;
    switch (node.type) {
        case NodeType::Text: {
            TextStyle text = textStyle(node, s);
            text.color = color;
            const Align align = node.textAlign == "centre" ? Align::Center
                                : node.textAlign == "droite" ? Align::Right : Align::Left;
            if (node.matrix) {
                drawMatrix(canvas, text, format(node.text, state), screen, align);
            } else {
                const std::string content = format(node.text, state);
                const std::string shown = node.capitals ? upperCase(content) : content;
                if (overCover_) {
                    TextStyle outline = text;
                    outline.color = Color{0, 0, 0, 200};
                    const float reach = std::max(1.0f, 1.5f * s);
                    for (const float dx : {-reach, reach}) {
                        for (const float dy : {-reach, reach}) {
                            drawText(canvas, outline, shown, {screen.x + dx, screen.y + dy, screen.w, screen.h}, align);
                        }
                    }
                    text.color = whitened(text.color);
                }
                drawText(canvas, text, shown, screen, align);
            }
            break;
        }
        case NodeType::Icon: {
            const float k = std::min(screen.w / node.viewW, screen.h / node.viewH);
            const float ox = screen.x + (screen.w - node.viewW * k) / 2;
            const float oy = screen.y + (screen.h - node.viewH * k) / 2;
            for (auto line : flattenPath(node.path)) {
                for (Point& p : line) {
                    p = {ox + p.x * k, oy + p.y * k};
                }
                if (node.filled) {
                    canvas.polygon(line, Paint::solid(color));
                }
                for (size_t i = 1; node.strokeWidth > 0 && i < line.size(); ++i) {
                    canvas.line(line[i - 1], line[i], node.strokeWidth * k, color);
                }
            }
            break;
        }
        case NodeType::Cover:
            if (state.cover.rgba) {
                Image image;
                image.width = state.cover.width;
                image.height = state.cover.height;
                image.rgba = *state.cover.rgba;
                canvas.draw(image, screen, node.radius * s);
            } else if (!node.font.empty()) {
                // Sans image : les initiales de l'album, de la station ou de l'artiste
                const std::string name = state.text("source") == "radio" || !state.has("album")
                                             ? state.text("principal")
                                             : state.text("album");
                TextStyle text = textStyle(node, s);
                text.color = node.color;
                drawText(canvas, text, initials(name), screen, Align::Center);
            }
            break;
        case NodeType::Spectrum: {
            const int bars = std::max(1, node.count);
            const float width = (screen.w - node.gap * s * (bars - 1)) / bars;
            if (node.ring > 0) {
                // En couronne : les graves en haut, puis dans le sens des aiguilles d'une montre.
                // Sans signal, chaque rayon garde un repère court.
                const Point center{screen.x + screen.w / 2, screen.y + screen.h / 2};
                const float outer = std::min(screen.w, screen.h) / 2;
                const float inner = outer * node.ring;
                for (int i = 0; i < bars; ++i) {
                    const int level = lit_ && !state.spectrum.empty()
                                          ? state.spectrum[static_cast<size_t>(i) * state.spectrum.size() / bars]
                                          : 0;
                    const float reach = inner + (outer - inner) * (0.12f + 0.88f * std::clamp(level, 0, 100) / 100.0f);
                    const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(bars);
                    const float dx = std::sin(angle), dy = -std::cos(angle);
                    canvas.line({center.x + dx * inner, center.y + dy * inner},
                                {center.x + dx * reach, center.y + dy * reach}, node.strokeWidth * s,
                                (i * 8 / bars) % 2 ? node.dimColor : color);
                }
                break;
            }
            for (int i = 0; i < bars && !state.spectrum.empty(); ++i) {
                const int level = state.spectrum[static_cast<size_t>(i) * state.spectrum.size() / bars];
                const float height = screen.h * std::clamp(level, 0, 100) / 100.0f;
                const float x = screen.x + i * (width + node.gap * s);
                const float bottom = screen.y + screen.h;
                // Barres découpées en segments, depuis le bas
                const float period = node.segmentPeriod > 0 ? node.segmentPeriod * s : height;
                const float segment = node.segment > 0 ? node.segment * s : height;
                for (float from = 0; from < height && period > 0; from += period) {
                    const float h = std::min(segment, height - from);
                    // La couleur d'un segment dépend de sa place dans l'échelle, pas de la barre
                    Color lit = node.palette.empty() ? color : node.palette[(i / 3) % node.palette.size()];
                    for (const auto& [threshold, step] : node.steps) {
                        if ((from + segment / 2) / screen.h >= threshold) {
                            lit = step;
                        }
                    }
                    canvas.fill({x, bottom - from - h, width, h}, Paint::solid(lit));
                }
            }
            break;
        }
        case NodeType::Progress:
        case NodeType::Slider: {
            if (node.type == NodeType::Progress && !node.field.empty()) {
                levelBar(canvas, node, box, state);
                break;
            }
            if (node.type == NodeType::Progress && node.count > 0) {
                waveform(canvas, node, box, state);
                break;
            }
            const bool slider = node.type == NodeType::Slider;
            const float ratio = static_cast<float>(std::clamp(
                slider ? state.number("volume") / 100 : state.number("progression"), 0.0, 1.0));
            const float thickness = node.size * s;      // « corps » : épaisseur de la rainure
            const Box groove{screen.x, screen.y + (screen.h - thickness) / 2, screen.w, thickness};
            canvas.fill(groove, Paint::solid(node.dimColor), thickness / 2);
            if (ratio > 0 && lit_) {
                canvas.fill({groove.x, groove.y, groove.w * ratio, groove.h}, Paint::solid(color), thickness / 2);
            }
            if (slider && node.segment > 0) {
                const float d = node.segment * s;       // diamètre du bouton
                const Box knob{groove.x + groove.w * ratio - d / 2, screen.y + (screen.h - d) / 2, d, d};
                canvas.shadow(knob, {0, 3 * s, 8 * s, 0, {0, 0, 0, 90}, false}, d / 2);
                canvas.fill(knob, node.activeFill, d / 2);
            }
            break;
        }
        case NodeType::List:
            list(canvas, node, box, state);
            break;
        case NodeType::Needle:
            needle(canvas, node, box, state);
            break;
        case NodeType::Dial:
            dial(canvas, node, box, state);
            break;
        case NodeType::Eye:
            eye(canvas, node, box, state);
            break;
        case NodeType::Ripples: {
            // Ronds dans l'eau : ils naissent au bord de la pochette, s'élargissent et s'effacent.
            // Ils vivent pendant la lecture et se figent sinon. Relevés ici, tracés par-dessus ensuite.
            const bool playing = lit_ && (state.text("etat") == "lecture" || state.flag("direct"));
            animating_ = animating_ || playing;
            const int rings = std::max(1, node.count);
            const Point center{screen.x + screen.w / 2, screen.y + screen.h / 2};
            const float half = std::min(screen.w, screen.h) / 2;
            for (int i = 0; i < rings; ++i) {
                const double phase = std::fmod((playing ? time_ / 4.2 : 0.0) + static_cast<double>(i) / rings, 1.0);
                const float grown = 1.0f - static_cast<float>((1 - phase) * (1 - phase));     // ralentit en s'éloignant
                Color faded = color;
                faded.a = static_cast<uint8_t>(color.a * (1.0 - phase));
                ripples_.push_back({center, half * (0.74f + 0.32f * grown), node.strokeWidth * s, faded});
            }
            break;
        }
        case NodeType::Bulbs: {
            // Une ampoule sur quatre est allumée ; la guirlande avance d'un cran par seconde de lecture
            const int bulbs = std::max(1, node.count);
            int phase = 0;
            if (lit_ && state.flag("marche")) {
                for (const char c : state.text("temps")) {
                    phase = c >= '0' && c <= '9' ? (phase * 10 + (c - '0')) % 4 : phase;
                }
            }
            const float d = screen.h;
            const float step = bulbs > 1 ? (screen.w - d) / static_cast<float>(bulbs - 1) : 0;
            for (int i = 0; i < bulbs; ++i) {
                const Box bulb{screen.x + i * step, screen.y, d, d};
                const bool on = lit_ && i % 4 == phase;
                if (on) {
                    canvas.shadow(bulb, {0, 0, 10 * s, 0, node.color, false}, d / 2);
                }
                canvas.fill(bulb, Paint::solid(on ? node.color : node.dimColor), d / 2);
            }
            break;
        }
        case NodeType::Steps:
            steps(canvas, node, box, state);
            break;
        default:
            break;
    }
}

// Deux nappes de fils en diagonale, en un seul masque : le coût ne dépend que de la surface
void View::weave(Canvas& canvas, const Node& node, const Box& screen) {
    const int x = static_cast<int>(std::lround(screen.x)), y = static_cast<int>(std::lround(screen.y));
    const int w = static_cast<int>(screen.w), h = static_cast<int>(screen.h);
    const int period = std::max(2, static_cast<int>(std::lround(node.stripePeriod * scale_)));
    const int thread = std::max(1, static_cast<int>(std::lround(node.stripes * scale_)));
    if (w <= 0 || h <= 0) {
        return;
    }
    std::vector<uint8_t> cover(static_cast<size_t>(w) * static_cast<size_t>(h), 0);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            const bool down = (col + row) % period < thread;
            const bool up = ((col - row) % period + period) % period < thread;
            cover[static_cast<size_t>(row) * w + col] = down && up ? 255 : down || up ? 170 : 0;
        }
    }
    canvas.mask(cover.data(), w, h, x, y, node.stripeColor);
}

// Cadran : graduation, noms à intervalles égaux et aiguille. À la radio, les stations de la bande ;
// pour un disque ou un fichier, les temps de la plage
void View::dial(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const float s = scale_;
    const Box screen = scaled(box);
    constexpr int kTicks = 80;
    for (int i = 0; i <= kTicks; ++i) {
        const float x = screen.x + (screen.w - 2 * s) * static_cast<float>(i) / kTicks;
        const bool major = i % 16 == 0;
        canvas.fill({x, screen.y + 8 * s, (major ? 2.0f : 1.5f) * s, (major ? 22.0f : 14.0f) * s},
                    Paint::solid(node.color));
    }
    if (!lit_) {
        return;
    }
    const bool radio = state.text("source") == "radio";
    std::vector<std::string> marks = radio ? state.dial : std::vector<std::string>{};
    if (!radio) {
        // « durée » est un texte « minutes:secondes »
        const std::string length = state.text("duree");
        const size_t colon = length.find(':');
        if (colon != std::string::npos) {
            const int total = std::atoi(length.c_str()) * 60 + std::atoi(length.c_str() + colon + 1);
            for (int i = 0; i < 6; ++i) {
                marks.push_back(formatClock(total * i / 5));
            }
        }
    }
    TextStyle text = textStyle(node, s);
    text.color = node.color;
    const float room = screen.w / 6;
    for (size_t i = 0; i < marks.size(); ++i) {
        const float at = marks.size() > 1 ? static_cast<float>(i) / static_cast<float>(marks.size() - 1) : 0.5f;
        const float wide = std::min(room - 8 * s, textWidth(text, marks[i]));
        const float left = screen.x + std::clamp(screen.w * at - wide / 2, 0.0f, screen.w - wide);
        drawText(canvas, text, marks[i], {left, screen.y + 34 * s, wide, screen.h - 34 * s}, Align::Left);
    }
    const char* field = radio ? "cadran.position" : "progression";
    if (state.has(field)) {
        const float at = static_cast<float>(std::clamp(state.number(field), 0.0, 1.0));
        canvas.fill({screen.x + (screen.w - 3 * s) * at, screen.y, 3 * s, 34 * s}, Paint::solid(node.activeColor),
                    1.5f * s);
    }
}

// Œil magique : le secteur sombre se referme quand le niveau monte
void View::eye(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const Box screen = scaled(box);
    const float radius = std::min(screen.w, screen.h) / 2;
    const Point center{screen.x + screen.w / 2, screen.y + screen.h / 2};
    const Box disc{center.x - radius, center.y - radius, 2 * radius, 2 * radius};
    canvas.fill(disc, Paint::solid(node.dimColor), radius);
    if (!lit_) {
        return;
    }
    canvas.fill(disc, Paint::radial(0.5f, 0.5f, {{0.0f, node.color}, {0.35f, node.color}, {0.75f, node.dimColor}}),
                radius);
    double level = -40;
    for (const char* field : {"niveau_g", "niveau_d"}) {
        if (state.has(field)) {
            level = std::max(level, state.number(field));
        }
    }
    const float open = static_cast<float>(std::clamp(-level / 40, 0.0, 1.0));
    const float half = (4 + 50 * open) * 3.14159265f / 180;
    std::vector<Point> wedge{center};
    for (int i = -4; i <= 4; ++i) {
        const float angle = half * static_cast<float>(i) / 4;
        wedge.push_back({center.x + std::sin(angle) * radius, center.y - std::cos(angle) * radius});
    }
    canvas.polygon(wedge, Paint::solid(node.dimColor));
    const float core = radius * 0.32f;
    canvas.fill({center.x - core, center.y - core, 2 * core, 2 * core}, Paint::solid(node.dimColor), core);
}

// Vu-mètre en gradins : la voie gauche monte de la gauche vers le milieu, la droite de la droite
void View::steps(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const Box screen = scaled(box);
    const int bars = std::max(3, node.count) | 1;           // impair : une marche au sommet
    const int middle = bars / 2;
    const float gap = node.gap * scale_;
    const float width = (screen.w - gap * static_cast<float>(bars - 1)) / static_cast<float>(bars);
    const auto level = [&](const char* field) {
        return lit_ && state.has(field) ? std::clamp((state.number(field) + 40) / 40, 0.0, 1.0) : 0.0;
    };
    const double left = level("niveau_g"), right = level("niveau_d");
    for (int i = 0; i < bars; ++i) {
        const int rank = i <= middle ? i : bars - 1 - i;    // rang depuis le bord
        const float height = screen.h * (0.3f + 0.7f * static_cast<float>(rank) / static_cast<float>(middle));
        const double reached = i < middle ? left : i > middle ? right : std::max(left, right);
        const bool on = reached * (middle + 1) > rank + 0.5;
        canvas.fill({screen.x + static_cast<float>(i) * (width + gap), screen.y + screen.h - height, width, height},
                    Paint::solid(on ? node.color : node.dimColor));
    }
}

// Couleur moyenne de la pochette, assombrie pour que le texte reste lisible dessus
Color View::coverTint(const Picture& cover) {
    if (cover.rgba != tinted_) {
        tinted_ = cover.rgba;
        uint64_t sum[3] = {0, 0, 0}, count = 0;
        for (size_t i = 0; i + 3 < tinted_->size(); i += 4 * 7) {
            for (size_t c = 0; c < 3; ++c) {
                sum[c] += (*tinted_)[i + c];
            }
            ++count;
        }
        count = std::max<uint64_t>(1, count);
        auto dimmed = [&](int c) { return static_cast<uint8_t>(sum[c] / count * 55 / 100); };
        tint_ = {dimmed(0), dimmed(1), dimmed(2), 255};
    }
    return tint_;
}

// Crête-mètre : segments allumés jusqu'au niveau mesuré ; « paliers » change la couleur en haut
void View::levelBar(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const float s = scale_;
    const Box screen = scaled(box);
    float ratio = 0;
    if (lit_ && state.has(node.field)) {
        const auto& [from, low] = node.scale[0];
        const auto& [to, high] = node.scale[1];
        const float value = static_cast<float>(state.number(node.field));
        ratio = low + (high - low) * std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    }
    canvas.fill(screen, Paint::solid(node.dimColor), node.radius * s);
    const float period = std::max(1.0f, node.segmentPeriod * s);
    for (float x = 0; x < screen.w * ratio; x += period) {
        Color lit = node.color;
        for (const auto& [threshold, step] : node.steps) {
            if (x / screen.w >= threshold) {
                lit = step;
            }
        }
        canvas.fill({screen.x + x, screen.y, std::min(node.segment * s, screen.w * ratio - x), screen.h},
                    Paint::solid(lit));
    }
}

// Forme d'onde de la maquette : un dessin fixe, seule la partie jouée change de couleur
void View::waveform(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const Box screen = scaled(box);
    const float gap = node.gap * scale_;
    const float width = (screen.w - gap * static_cast<float>(node.count - 1)) / static_cast<float>(node.count);
    const double played = lit_ ? std::clamp(state.number("progression"), 0.0, 1.0) : 0.0;
    for (int i = 0; i < node.count; ++i) {
        const float shape = 0.18f + 0.78f * std::fabs(std::sin(i * 0.37f) * std::cos(i * 0.11f + 1));
        const float height = screen.h * shape;
        const bool done = static_cast<double>(i) / node.count < played;
        canvas.fill({screen.x + static_cast<float>(i) * (width + gap), screen.y + (screen.h - height) / 2, width,
                     height},
                    Paint::solid(done ? node.color : node.dimColor), std::min(width / 2, 2 * scale_));
    }
}

// L'angle suit l'échelle du style, droite par morceaux ; éteint ou sans mesure : en butée basse
void View::needle(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    if (node.scale.size() < 2) {
        return;
    }
    const float value = lit_ && state.has(node.field) ? static_cast<float>(state.number(node.field))
                                                      : node.scale.front().first;
    float degrees = node.scale.front().second;
    for (size_t i = 1; i < node.scale.size(); ++i) {
        const auto& [v0, a0] = node.scale[i - 1];
        const auto& [v1, a1] = node.scale[i];
        if (value > v0 && v1 > v0) {
            degrees = a0 + (a1 - a0) * std::min(1.0f, (value - v0) / (v1 - v0));
        }
    }
    const float s = scale_;
    const float radians = degrees * 3.14159265f / 180;
    const float dx = std::sin(radians), dy = -std::cos(radians);
    const float cx = (box.x + node.pivotX) * s, cy = (box.y + node.pivotY) * s;
    canvas.line({cx + dx * node.inner * s, cy + dy * node.inner * s},
                {cx + dx * node.reach * s, cy + dy * node.reach * s},
                std::max(1.0f, node.strokeWidth * s), node.color);
    if (node.hasPeak && lit_ && state.has(node.field) && value >= node.peak) {
        const float r = node.peakRadius * s;
        canvas.fill({(box.x + node.peakX) * s - r, (box.y + node.peakY) * s - r, 2 * r, 2 * r},
                    Paint::solid(node.peakColor), r);
    }
}

void View::list(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state) {
    const auto& items = node.items == "memoires" ? state.memories : state.list;
    if (node.columns > 0) {
        // Pistes en boutons : la page suit celle qui se joue, sans empêcher de feuilleter
        if (node.items != "memoires") {
            const int perPage = node.columns * gridRows(node, box.h);
            for (size_t i = 0; i < items.size(); ++i) {
                if (items[i].current && followed_ != static_cast<int>(i)) {
                    followed_ = static_cast<int>(i);
                    page_ = followed_ / perPage;
                }
            }
        }
        grid(canvas, node, box, items);
        return;
    }
    // Une liste extensible montre autant de lignes entières que sa place en tient
    const int rows = node.flex > 0
                         ? std::max(1, static_cast<int>((box.h - node.pad[0] - node.pad[2]) / node.size))
                         : std::max(1, node.count);
    int current = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        if (items[i].current) {
            current = static_cast<int>(i);
        }
    }
    if (node.skipCurrent) {
        ++current;
    }
    const int first = std::clamp(current, 0, std::max(0, static_cast<int>(items.size()) - rows));
    const float rowHeight = node.size;          // « corps » : hauteur d'une ligne
    Node label = node;
    label.size = node.segment;                  // « segments » : corps du texte
    for (int r = 0; r < rows && first + r < static_cast<int>(items.size()); ++r) {
        const ListItem& item = items[first + r];
        const Box row{box.x + node.pad[3], box.y + node.pad[0] + r * rowHeight,
                      box.w - node.pad[1] - node.pad[3], rowHeight};
        TextStyle text = textStyle(label, scale_);
        text.color = item.current ? node.activeColor : node.color;
        drawText(canvas, text, item.number, scaled({row.x, row.y, 32, row.h}));
        const float detail = textWidth(text, item.detail) / scale_;
        drawText(canvas, text, item.filled ? item.text : "—",
                 scaled({row.x + 46, row.y, row.w - 62 - detail, row.h}));
        if (!item.current) {
            text.color = node.dimColor;
        }
        drawText(canvas, text, item.detail, scaled(row), Align::Right);
        Color rule = node.color;
        rule.a = 38;
        canvas.fill(scaled({row.x, row.y + row.h - 1, row.w, 1}), Paint::solid(rule));
        if (!node.command.empty()) {
            const int value = node.command == "memoire" ? first + r + 1 : first + r;
            zones_.push_back({&node, scaled(row), value, node.command, {}});
        }
    }
}

int View::gridRows(const Node& node, float height) {
    const int rows = std::max(1, node.count);
    return node.rowPitch > 0 ? std::max(rows, static_cast<int>(height / node.rowPitch)) : rows;
}

// Grille de boutons : le logo de la station, son numéro tant que la mémoire est libre
void View::grid(Canvas& canvas, const Node& node, const Box& box, const std::vector<ListItem>& items) {
    const float s = scale_;
    const int columns = node.columns;
    const int rows = gridRows(node, box.h);
    const int perPage = columns * rows;
    const int pages = std::max(1, (static_cast<int>(items.size()) + perPage - 1) / perPage);
    page_ = (page_ % pages + pages) % pages;        // après la dernière page, la première
    constexpr float kGap = 6, kPager = 30;
    const float foot = pages > 1 ? kPager + kGap : 0;
    const float w = (box.w - kGap * static_cast<float>(columns + 1)) / static_cast<float>(columns);
    const float h = (box.h - foot - kGap * static_cast<float>(rows + 1)) / static_cast<float>(rows);
    const WindowStyle& colors = style_.window;
    TextStyle text = textStyle(node, s);
    text.size = node.segment * s;

    for (int i = 0; i < perPage && page_ * perPage + i < static_cast<int>(items.size()); ++i) {
        const int slot = page_ * perPage + i;
        const ListItem& item = items[static_cast<size_t>(slot)];
        Box cell{box.x + kGap + static_cast<float>(i % columns) * (w + kGap),
                 box.y + kGap + static_cast<float>(i / columns) * (h + kGap), w, h};
        const int value = node.command == "memoire" ? slot + 1 : slot;
        const Zone* shown = shownPress();
        const bool pressed = shown && shown->node == &node && shown->value == value;
        if (!node.command.empty()) {
            zones_.push_back({&node, scaled(cell), value, node.command, {}});
        }
        cell.y += pressed ? 2.0f : 0.0f;
        canvas.shadow(scaled(cell), {0, (pressed ? 1 : 3) * s, 4 * s, 0, {70, 48, 20, 90}, false}, 9 * s);
        canvas.fill(scaled(cell), Paint::solid(item.filled ? colors.key : colors.panel), 9 * s);
        if (pressed) {
            pressMark(canvas, cell, 9, 0, 0);
        }
        const Box inner{cell.x + 4, cell.y + 4, cell.w - 8, cell.h - 8};
        const Picture& logo = item.picture;
        if (!lit_) {
            continue;       // éteint : la touche seule
        }
        const bool pictured = item.filled && logo.rgba && logo.width > 0 && logo.height > 0;
        if (node.labels && !pictured) {
            // Voyant et numéro, le libellé dessous
            TextStyle number = textStyle(node, s);
            number.color = item.current ? node.activeColor : node.color;
            const float half = inner.h / 2;
            drawText(canvas, number, item.number, scaled({inner.x, inner.y, inner.w, half}), Align::Center);
            const float dot = 3 * s;
            const float at = (inner.x + inner.w / 2) * s - textWidth(number, item.number) / 2 - 9 * s;
            canvas.fill({at - dot, (inner.y + half / 2) * s - dot, 2 * dot, 2 * dot},
                        Paint::solid(item.current ? node.activeColor : colors.panel), dot);
            TextStyle name = text;
            name.color = item.filled ? node.dimColor : colors.dim;
            const float wide = std::min(inner.w * s, textWidth(name, item.text));
            drawText(canvas, name, item.text,
                     {(inner.x + inner.w / 2) * s - wide / 2, (inner.y + half) * s, wide, half * s});
        } else if (pictured) {
            const float k = std::min(inner.w / static_cast<float>(logo.width),
                                     inner.h / static_cast<float>(logo.height));
            const float width = static_cast<float>(logo.width) * k, height = static_cast<float>(logo.height) * k;
            Image image;
            image.width = logo.width;
            image.height = logo.height;
            image.rgba = *logo.rgba;
            canvas.draw(image, scaled({inner.x + (inner.w - width) / 2, inner.y + (inner.h - height) / 2, width,
                                       height}), 6 * s);
        } else {
            // Sans logo : les initiales de la station ; mémoire libre : son numéro
            text.color = item.filled ? node.color : node.dimColor;
            drawText(canvas, text, item.filled ? initials(item.text) : item.number, scaled(inner), Align::Center);
        }
        if (item.current && !node.labels) {
            canvas.stroke(scaled(cell), Paint::solid(node.activeColor), 3 * s, 9 * s);
        }
    }
    if (pages <= 1) {
        return;
    }
    const float y = box.y + box.h - kPager - kGap;
    constexpr float kArrow = 72;
    for (const int step : {-1, 1}) {
        const Box button{step < 0 ? box.x + kGap : box.x + box.w - kGap - kArrow, y, kArrow, kPager};
        const bool pressed = held_ && held_->command == kPage && held_->value == step;
        canvas.fill(scaled(button), Paint::solid(pressed ? node.activeColor : colors.key), 8 * s);
        const float cx = (button.x + button.w / 2) * s, cy = (button.y + button.h / 2) * s;
        const float d = static_cast<float>(step) * 7 * s;
        canvas.polygon({{cx + d, cy}, {cx - d, cy - 8 * s}, {cx - d, cy + 8 * s}},
                       Paint::solid(pressed ? colors.key : node.color));
        zones_.push_back({nullptr, scaled(button), step, kPage, {}});
    }
    text.color = node.color;
    drawText(canvas, text, std::to_string(page_ + 1) + " / " + std::to_string(pages),
             scaled({box.x, y, box.w, kPager}), Align::Center);
}

// La pochette couvre tout le fond, rognée au centre, puis le voile du style assure la lecture.
// Un fond sans couleur propre déborde un peu du texte qu'il porte
void View::backdrop(Canvas& canvas, const Node& node, const Box& screen, const Picture& cover) {
    const float margin = node.hasFill ? 0 : 10 * scale_;
    const Box area{screen.x - margin, screen.y - margin, screen.w + 2 * margin, screen.h + 2 * margin};
    if (area.w < 1 || area.h < 1) {
        return;
    }
    const float ratio = area.w / area.h;
    const int w = std::max(1, std::min(cover.width, static_cast<int>(std::lround(cover.height * ratio))));
    const int h = std::max(1, std::min(cover.height, static_cast<int>(std::lround(cover.width / ratio))));
    if (croppedFrom_ != cover.rgba->data() || cropped_.width != w || cropped_.height != h) {
        cropped_.width = w;
        cropped_.height = h;
        cropped_.rgba.resize(static_cast<size_t>(w) * h * 4);
        const int left = (cover.width - w) / 2, top = (cover.height - h) / 2;
        for (int y = 0; y < h; ++y) {
            const auto from = cover.rgba->begin() + (static_cast<size_t>(top + y) * cover.width + left) * 4;
            std::copy(from, from + w * 4, cropped_.rgba.begin() + static_cast<size_t>(y) * w * 4);
        }
        croppedFrom_ = cover.rgba->data();
    }
    const float radius = (node.radius > 0 ? node.radius : 12) * scale_;
    canvas.draw(cropped_, area, radius);
    canvas.fill(area, Paint::solid(node.veil), radius);
}

// Afficheur à points : des caractères d'un point d'épaisseur. Le texte prend la hauteur de sa
// place, rapetisse s'il est long, puis est coupé. Les points éteints restent à peine visibles
void View::drawMatrix(Canvas& canvas, const TextStyle& style, const std::string& text, const Box& box,
                      Align align) {
    if (text.empty() || box.w <= 0 || box.h <= 0) {
        return;
    }
    std::vector<DotGlyph> glyphs;
    if (!dotText(text, glyphs)) {
        drawText(canvas, style, text, box, align);     // écriture que la police à points n'a pas
        return;
    }
    constexpr int kCell = kDotColumns + 1;
    const float full = box.h / static_cast<float>(kDotRows);
    const int count = static_cast<int>(glyphs.size());
    const float fitted = box.w / static_cast<float>(std::max(1, count * kCell - 1));
    const float pitch = std::max(2.0f, std::min(full, std::max(fitted, full * 0.65f)));
    const int cells = std::max(1, static_cast<int>((box.w / pitch + 1) / kCell));
    if (count > cells) {
        std::vector<DotGlyph> dots;
        dotText("...", dots);
        glyphs.resize(static_cast<size_t>(std::max(0, cells - 3)));
        glyphs.insert(glyphs.end(), dots.begin(), dots.begin() + std::min(3, cells));
    }
    const int length = static_cast<int>(glyphs.size());
    const int spare = cells - length;
    const int first = align == Align::Center ? spare / 2 : align == Align::Right ? spare : 0;

    const int width = static_cast<int>(std::ceil((cells * kCell - 1) * pitch));
    const int height = static_cast<int>(std::ceil(kDotRows * pitch));
    std::vector<uint8_t> coverage(static_cast<size_t>(width) * height, 0);
    const float radius = pitch * 0.45f;
    const auto dot = [&](int column, int row, float peak) {
        const float cx = (column + 0.5f) * pitch, cy = (row + 0.5f) * pitch;
        for (int y = static_cast<int>(cy - radius); y <= static_cast<int>(cy + radius); ++y) {
            for (int x = static_cast<int>(cx - radius); x <= static_cast<int>(cx + radius); ++x) {
                if (x < 0 || y < 0 || x >= width || y >= height) {
                    continue;
                }
                const float away = std::hypot(x + 0.5f - cx, y + 0.5f - cy);
                const float part = std::clamp(radius + 0.5f - away, 0.0f, 1.0f);
                uint8_t& out = coverage[static_cast<size_t>(y * width + x)];
                out = std::max(out, static_cast<uint8_t>(part * peak));
            }
        }
    };
    for (int cell = 0; cell < cells; ++cell) {
        const int index = cell - first;
        const bool written = index >= 0 && index < length;
        for (int row = 0; row < kDotRows; ++row) {
            for (int column = 0; column < kDotColumns; ++column) {
                if (written && (glyphs[static_cast<size_t>(index)][row] >> (kDotColumns - 1 - column) & 1)) {
                    dot(cell * kCell + column, row, 255);
                } else if (!overCover_ && row >= kDotBody && row < kDotBody + 7) {
                    dot(cell * kCell + column, row, 20);
                }
            }
        }
    }
    const int left = static_cast<int>(std::lround(box.x));
    const int top = static_cast<int>(std::lround(box.y + (box.h - height) / 2));
    Color ink = style.color;
    if (overCover_) {
        // Sur la pochette : un contour sombre détache les points, éclaircis vers le blanc
        const int reach = std::max(2, static_cast<int>(std::lround(pitch * 0.55f)));
        const int w = width + 2 * reach, h = height + 2 * reach;
        std::vector<uint8_t> halo(static_cast<size_t>(w) * h, 0);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const uint8_t lit = coverage[static_cast<size_t>(y) * width + x];
                if (lit < 128) {
                    continue;
                }
                for (int dy = -reach; dy <= reach; ++dy) {
                    for (int dx = -reach; dx <= reach; ++dx) {
                        if (dx * dx + dy * dy <= reach * reach) {
                            halo[static_cast<size_t>(y + reach + dy) * w + (x + reach + dx)] = 225;
                        }
                    }
                }
            }
        }
        canvas.mask(halo.data(), w, h, left - reach, top - reach, Color{0, 0, 0, 255});
        ink = whitened(ink);
    }
    canvas.mask(coverage.data(), width, height, left, top, ink);
}

void View::render(Canvas& canvas, const ScreenState& state) {
    compose(canvas, state);
    ripple(canvas, nullptr);
}

// Tracés par-dessus l'écran composé, qu'ils laissent intact ; rend la zone qu'ils couvrent
IRect View::ripple(Canvas& canvas, std::vector<SavedPixel>* under) {
    IRect covered;
    for (const Ripple& r : ripples_) {
        canvas.ring(r.center, r.radius, r.width, r.color, under);
        const int reach = static_cast<int>(std::ceil(r.radius + r.width / 2 + 1));
        const IRect area{static_cast<int>(r.center.x) - reach, static_cast<int>(r.center.y) - reach,
                         2 * reach + 1, 2 * reach + 1};
        covered = covered.unite(area.intersect(canvas.bounds()));
    }
    return covered;
}

void View::compose(Canvas& canvas, const ScreenState& state) {
    ripples_.clear();
    zones_.clear();
    lit_ = state.flag("marche");
    animating_ = false;
    if (flash_ && shownAt_ >= 0 && time_ - shownAt_ >= kPressShown) {
        flash_.reset();
    }
    if ((held_ || flash_) && shownAt_ < 0) {
        shownAt_ = time_;
    }
    if (root_) {
        paint(canvas, *root_, {0, 0, width_, height_}, state, false);
        if (state.window.kind != WindowKind::None) {
            window(canvas, state);
            ripples_.clear();     // rien ne passe devant une fenêtre
        }
    }
    animating_ = animating_ || flash_.has_value();      // à redessiner pour l'éteindre
}

const View::Zone* View::shownPress() const {
    return held_ ? &*held_ : flash_ ? &*flash_ : nullptr;
}

// Voile et double contour aux couleurs du style : visibles autour du doigt, sur tout fond
void View::pressMark(Canvas& canvas, const Box& box, float radius, float cut, float skew) {
    const float s = scale_;
    const Box screen = scaled(box);
    Color veil = style_.window.accent;
    veil.a = 80;
    const Color accent = style_.window.accent;
    if (cut > 0 || skew > 0) {
        const std::vector<Point> corners = skew > 0 ? slanted(screen, skew * s) : octagon(screen, cut * s);
        canvas.polygon(corners, Paint::solid(veil));
        for (size_t i = 0; i < corners.size(); ++i) {
            canvas.line(corners[i], corners[(i + 1) % corners.size()], 5 * s, accent);
        }
        return;
    }
    canvas.fill(screen, Paint::solid(veil), radius * s);
    canvas.stroke(screen, Paint::solid(accent), 5 * s, radius * s);
    const Box inner{screen.x + 5 * s, screen.y + 5 * s, screen.w - 10 * s, screen.h - 10 * s};
    canvas.stroke(inner, Paint::solid(style_.window.panel), 2 * s, std::max(0.0f, radius - 5) * s);
}

std::vector<IRect> View::update(Canvas& canvas, const ScreenState& state) {
    std::vector<DrawOp> ops;
    canvas.resetClip();
    // Les tracés animés de l'image précédente sont d'abord effacés
    if (drawn_.empty()) {
        under_.clear();
    } else {
        canvas.restore(under_);
    }
    canvas.record(&ops);
    compose(canvas, state);
    canvas.record(nullptr);
    std::vector<IRect> areas;
    if (drawn_.empty()) {
        areas.push_back({0, 0, canvas.width(), canvas.height()});
    } else {
        areas = changedAreas(drawn_, ops);
    }
    for (const IRect& area : areas) {
        canvas.setClip(area);
        compose(canvas, state);
    }
    canvas.resetClip();
    const IRect covered = ripple(canvas, &under_);
    for (const IRect& area : {rippled_, covered}) {
        if (!area.empty()) {
            areas.push_back(area);
        }
    }
    rippled_ = covered;
    drawn_ = std::move(ops);
    return areas;
}

const View::Zone* View::zoneAt(float x, float y) const {
    for (auto it = zones_.rbegin(); it != zones_.rend(); ++it) {
        const Box& b = it->box;
        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
            return &*it;
        }
    }
    return nullptr;
}

Command View::command(const Zone& zone, Phase phase, float x) const {
    int value = zone.value;
    // Curseur, ou bouton tournant : le volume est la place du doigt en largeur
    if (zone.node && (zone.node->type == NodeType::Slider || zone.node->type == NodeType::Needle) &&
        zone.box.w > 0) {
        value = static_cast<int>(std::lround(std::clamp((x - zone.box.x) / zone.box.w, 0.0f, 1.0f) * 100));
    }
    return {zone.command, phase, value, zone.text};
}

namespace {

constexpr const char* kBand = "egaliseur.bande";

// La zone porte l'étendue ; le doigt peut dépasser la piste, le niveau y reste
Command bandCommand(const Box& track, int band, const std::string& range, float y) {
    const float ratio = track.h > 0 ? std::clamp((y - track.y) / track.h, 0.0f, 1.0f) : 0.5f;
    const int level = static_cast<int>(std::lround(static_cast<float>(std::atoi(range.c_str())) * (1 - 2 * ratio)));
    return {kBand, Phase::Press, band, std::to_string(level)};
}

} // namespace

std::vector<Command> View::press(float x, float y) {
    const Zone* zone = zoneAt(x, y);
    if (!zone) {
        return {};
    }
    held_ = *zone;
    flash_.reset();
    shownAt_ = -1;
    if (zone->command == kBand) {
        return {bandCommand(zone->box, zone->value, zone->text, y)};
    }
    // Fenêtre : la touche s'allume, la commande part au relâchement, une seule fois
    if (!zone->node) {
        return {};
    }
    const bool slides = zone->node->type == NodeType::Slider || zone->node->type == NodeType::Needle;
    return {command(*zone, slides ? Phase::Tap : Phase::Press, x)};
}

bool View::touches(float x, float y) {
    return zoneAt(x, y) != nullptr;
}

std::vector<Command> View::move(float x, float y) {
    if (held_ && held_->command == kBand) {
        // La piste sous le doigt, dans la rangée saisie : on peut balayer les bandes
        for (const Zone& zone : zones_) {
            if (zone.command == kBand && zone.box.y == held_->box.y && x >= zone.box.x &&
                x < zone.box.x + zone.box.w) {
                return {bandCommand(zone.box, zone.value, zone.text, y)};
            }
        }
        return {};
    }
    for (const Zone& zone : zones_) {
        if (held_ && zone.node && zone.node == held_->node &&
            (zone.node->type == NodeType::Slider || zone.node->type == NodeType::Needle)) {
            return {command(zone, Phase::Tap, x)};
        }
    }
    return {};
}

std::vector<Command> View::release(float x, float y) {
    const std::optional<Zone> held = std::move(held_);
    held_.reset();
    // Pages de la grille : affaire du seul dessin, rien n'est envoyé à l'appareil
    if (held && held->command == kPage) {
        const Zone* zone = zoneAt(x, y);
        if (zone && zone->command == kPage && zone->value == held->value) {
            page_ += held->value;
        }
        return {};
    }
    if (held && held->command == kBand) {
        return {Command{kBand, Phase::Release, held->value, {}}};
    }
    if (!held || (held->node && (held->node->type == NodeType::Slider || held->node->type == NodeType::Needle))) {
        return {};
    }
    const Zone* zone = zoneAt(x, y);
    const bool same = zone && zone->node == held->node && zone->value == held->value &&
                      zone->command == held->command && zone->text == held->text;
    if (same && held->node) {
        flash_ = held;
    }
    if (!held->node) {
        return same ? std::vector<Command>{{held->command, Phase::Tap, held->value, held->text}}
                    : std::vector<Command>{};
    }
    return {Command{held->command, same ? Phase::Release : Phase::Cancel, held->value, {}}};
}

} // namespace cdpstyle
