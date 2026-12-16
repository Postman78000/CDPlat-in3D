// Fenêtres des appareils (listes, saisie, code, message), dessinées par le moteur aux couleurs du
// style. Tant qu'une fenêtre est ouverte, elle seule répond aux contacts
#include "view.h"

#include <cmath>

namespace cdpstyle {
namespace {

constexpr float kGap = 10;
constexpr float kRow = 52;      // ligne de liste
constexpr float kKey = 54;      // touche

// Coupe un texte en lignes qui tiennent dans `width`
std::vector<std::string> wrap(const TextStyle& style, const std::string& text, float width) {
    std::vector<std::string> lines;
    std::string line;
    size_t start = 0;
    while (start < text.size()) {
        const size_t end = std::min(text.find(' ', start), text.size());
        const std::string word = text.substr(start, end - start);
        const std::string joined = line.empty() ? word : line + " " + word;
        if (!line.empty() && textWidth(style, joined) > width) {
            lines.push_back(line);
            line = word;
        } else {
            line = joined;
        }
        start = end + 1;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

} // namespace

void View::label(Canvas& canvas, const std::string& text, const Box& box, float size, Color color, Align align) {
    const auto font = style_.fonts.find(style_.window.font);
    TextStyle style{font == style_.fonts.end() ? nullptr : font->second.get(), size * scale_, 0, color};
    drawText(canvas, style, text, scaled(box), align);
}

void View::key(Canvas& canvas, const Box& box, const std::string& text, const std::string& command, int value,
               const std::string& typed) {
    const WindowStyle& w = style_.window;
    const bool pressed = held_ && !held_->node && held_->command == command && held_->value == value &&
                         held_->text == typed;
    canvas.fill(scaled(box), Paint::solid(pressed ? w.accent : w.key), 10 * scale_);
    label(canvas, text, box, text.size() > 2 ? 17.0f : 22.0f, pressed ? w.panel : w.text, Align::Center);
    zones_.push_back({nullptr, scaled(box), value, command, typed});
}

// Touche à flèche : la police n'a pas forcément le caractère
void View::arrow(Canvas& canvas, const Box& box, bool up, int value) {
    key(canvas, box, "", "fenetre.defiler", value, "");
    const float cx = box.x + box.w / 2, cy = box.y + box.h / 2, d = up ? 9.0f : -9.0f;
    const float s = scale_;
    canvas.polygon({{cx * s, (cy - d) * s}, {(cx + 12) * s, (cy + d) * s}, {(cx - 12) * s, (cy + d) * s}},
                   Paint::solid(style_.window.text));
}

void View::window(Canvas& canvas, const ScreenState& state) {
    const Window& window = state.window;
    const WindowStyle& w = style_.window;
    zones_.clear();
    canvas.fill(scaled({0, 0, width_, height_}), Paint::solid(w.veil));

    const float width = std::min(width_ - 24, window.kind == WindowKind::Keypad ? 380.0f : 720.0f);
    const float height = std::min(height_ - 24, window.kind == WindowKind::Message  ? 340.0f
                                                : window.kind == WindowKind::Keypad ? 460.0f
                                                                                    : 640.0f);
    const Box panel{(width_ - width) / 2, (height_ - height) / 2, width, height};
    canvas.shadow(scaled(panel), {0, 12 * scale_, 40 * scale_, 0, {0, 0, 0, 120}, false}, 20 * scale_);
    canvas.fill(scaled(panel), Paint::solid(w.panel), 20 * scale_);

    const float x = panel.x + 20, inner = panel.w - 40;
    float y = panel.y + 16;
    const float bottom = panel.y + panel.h - 16;

    std::string title = window.title;
    if (title.empty()) {
        title = window.kind == WindowKind::Keypad    ? format("@fenetre_code", state)
                : window.kind == WindowKind::TextInput
                    ? format(state.text("source") == "radio" ? "@fenetre_recherche" : "@fenetre_renommer", state)
                    : std::string();
    }
    // Le pavé de code n'a pas de fermeture : c'est la règle de l'appareil
    const bool closable = window.kind == WindowKind::List || window.kind == WindowKind::TextInput;
    label(canvas, title, {x, y, inner - (closable ? 130.0f : 0.0f), 40}, 22, w.text, Align::Left);
    if (closable) {
        key(canvas, {x + inner - 120, y, 120, 40}, format("@fenetre_fermer", state), "fenetre.fermer", 0, "");
    }
    y += 40 + kGap;

    if (window.kind == WindowKind::List) {
        const float foot = bottom - kKey;
        if (window.loading) {
            label(canvas, format("@fenetre_attente", state), {x, y, inner, kRow}, 19, w.dim, Align::Center);
        }
        const int count = static_cast<int>(window.items.size());
        const int rows = std::max(1, static_cast<int>((foot - kGap - y) / kRow));
        const int first = std::clamp(window.selected - rows / 2, 0, std::max(0, count - rows));
        for (int i = first; i < std::min(count, first + rows) && !window.loading; ++i) {
            const ListItem& item = window.items[static_cast<size_t>(i)];
            const Box row{x, y + (i - first) * kRow, inner, kRow - 4};
            const bool selected = i == window.selected;
            if (selected) {
                canvas.fill(scaled(row), Paint::solid(w.key), 8 * scale_);
            }
            const float detail = item.detail.empty() ? 0.0f : 90.0f;
            label(canvas, item.text, {row.x + 12, row.y, row.w - 24 - detail, row.h}, 19,
                  selected || item.current ? w.accent : w.text, Align::Left);
            label(canvas, item.detail, {row.x, row.y, row.w - 12, row.h}, 17, w.dim, Align::Right);
            zones_.push_back({nullptr, scaled(row), i, "fenetre.choisir", ""});
        }
        const int page = std::max(1, rows - 1);
        const float half = (inner - kGap) / 2;
        arrow(canvas, {x, foot, half, kKey}, true, -page);
        arrow(canvas, {x + half + kGap, foot, half, kKey}, false, page);
    } else if (window.kind == WindowKind::TextInput) {
        const Box field{x, y, inner, kKey};
        canvas.fill(scaled(field), Paint::solid(w.key), 10 * scale_);
        label(canvas, window.input + "_", {field.x + 14, field.y, field.w - 28, field.h}, 24, w.accent, Align::Left);
        y += kKey + kGap;
        std::string found = window.loading ? format("@fenetre_attente", state) : std::string();
        if (!window.loading && !window.lines.empty()) {
            found = window.lines.front();
        }
        label(canvas, found, {x, y, inner, 34}, 19, w.text, Align::Center);

        // Clavier calé en bas
        const char* letters[] = {"1234567890", "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN"};
        float top = bottom - 5 * kKey - 4 * kGap;
        const float cell = (inner - 9 * 6) / 10;
        for (const char* row : letters) {
            const std::string keys = row;
            float left = x + (inner - (keys.size() * (cell + 6) - 6)) / 2;
            for (const char c : keys) {
                key(canvas, {left, top, cell, kKey}, std::string(1, c), "fenetre.saisie", 0, std::string(1, c));
                left += cell + 6;
            }
            top += kKey + kGap;
        }
        const float part = (inner - 4 * 6) / 8;
        key(canvas, {x, top, 2 * part, kKey}, format("@fenetre_espace", state), "fenetre.saisie", 0, " ");
        key(canvas, {x + 2 * part + 6, top, 2 * part, kKey}, format("@fenetre_effacer", state),
            "fenetre.effacer", 0, "");
        arrow(canvas, {x + 4 * part + 12, top, part, kKey}, true, -1);
        arrow(canvas, {x + 5 * part + 18, top, part, kKey}, false, 1);
        key(canvas, {x + 6 * part + 24, top, 2 * part, kKey}, format("@fenetre_valider", state),
            "fenetre.valider", 0, "");
    } else if (window.kind == WindowKind::Keypad) {
        label(canvas, window.input, {x, y, inner, kKey}, 34, w.accent, Align::Center);
        const float cell = (inner - 2 * kGap) / 3;
        const float top = bottom - 4 * kKey - 3 * kGap;
        for (int i = 0; i < 12; ++i) {
            const Box box{x + static_cast<float>(i % 3) * (cell + kGap), top + static_cast<float>(i / 3) * (kKey + kGap), cell, kKey};
            if (i == 9) {
                key(canvas, box, format("@fenetre_effacer", state), "fenetre.effacer", 0, "");
            } else if (i == 11) {
                key(canvas, box, "OK", "fenetre.valider", 0, "");
            } else {
                const std::string digit = std::to_string(i == 10 ? 0 : i + 1);
                key(canvas, box, digit, "fenetre.saisie", 0, digit);
            }
        }
    } else if (window.kind == WindowKind::Message) {
        const auto font = style_.fonts.find(w.font);
        const TextStyle style{font == style_.fonts.end() ? nullptr : font->second.get(), 19, 0, w.text};
        for (const std::string& paragraph : window.lines) {
            for (const std::string& line : wrap(style, paragraph, inner)) {
                if (y + 28 > bottom - kKey - kGap) {
                    break;
                }
                label(canvas, line, {x, y, inner, 28}, 19, w.text, Align::Center);
                y += 28;
            }
        }
        const float half = (inner - kGap) / 2;
        if (window.confirm) {
            key(canvas, {x, bottom - kKey, half, kKey}, format("@fenetre_valider", state), "fenetre.valider", 0, "");
        }
        key(canvas, {window.confirm ? x + half + kGap : x, bottom - kKey, window.confirm ? half : inner, kKey},
            format("@fenetre_fermer", state), "fenetre.fermer", 0, "");
    }
}

} // namespace cdpstyle
