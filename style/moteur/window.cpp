// Fenêtres des appareils (listes, saisie, code, message), dessinées par le moteur aux couleurs du
// style. Tant qu'une fenêtre est ouverte, elle seule répond aux contacts
#include "view.h"

#include <cctype>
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

// Œil ouvert : la saisie est lisible ; fermé (barré) : elle est masquée
void View::eye(Canvas& canvas, const Box& box, bool open) {
    key(canvas, box, "", "fenetre.oeil", 0, "");
    const float cx = box.x + box.w / 2, cy = box.y + box.h / 2;
    const float s = scale_;
    const Color color = style_.window.text;
    constexpr int kSteps = 12;
    constexpr float kHalf = 15.0f, kHeight = 9.0f;
    for (const float side : {-1.0f, 1.0f}) {
        for (int i = 0; i < kSteps; ++i) {
            const auto at = [&](int step) {
                const float t = 2.0f * static_cast<float>(step) / kSteps - 1.0f;
                return Point{(cx + t * kHalf) * s, (cy + side * kHeight * (1.0f - t * t)) * s};
            };
            canvas.line(at(i), at(i + 1), 2.0f * s, color);
        }
    }
    canvas.fill(scaled({cx - 4, cy - 4, 8, 8}), Paint::solid(color), 4 * s);
    if (!open) {
        canvas.line({(cx - 13) * s, (cy + 12) * s}, {(cx + 13) * s, (cy - 12) * s}, 2.5f * s, color);
    }
}

// Rangée de pochettes à plat : la centrale en grand, ses voisines de part et d'autre
void View::coversBody(Canvas& canvas, const ScreenState& state, const Box& area) {
    const Window& window = state.window;
    const WindowStyle& w = style_.window;
    const int count = static_cast<int>(window.items.size());
    constexpr float kText = 70;
    const float foot = area.y + area.h - kKey;
    const float room = foot - kGap - kText - area.y;
    // Une voisine au moins de chaque côté, même sur un écran étroit
    const float big = std::max(40.0f, std::min(room, (area.w / 2 - kGap) / (0.5f + 0.62f)));
    const float small = big * 0.62f;
    const float middle = area.x + area.w / 2;
    const float top = area.y + (room - big) / 2;

    for (int i = 0; i < count; ++i) {
        const ListItem& item = window.items[static_cast<size_t>(i)];
        const int offset = i - window.selected;
        const float side = offset == 0 ? big : small;
        float x = middle - big / 2;
        if (offset != 0) {
            const float step = static_cast<float>(std::abs(offset) - 1) * (small + kGap);
            x = offset > 0 ? middle + big / 2 + kGap + step : middle - big / 2 - kGap - step - small;
        }
        if (x < area.x - 1 || x + side > area.x + area.w + 1) {
            continue;       // pas la place
        }
        const Box box{x, top + (big - side) / 2, side, side};
        canvas.shadow(scaled(box), {0, 4 * scale_, 10 * scale_, 0, {0, 0, 0, 90}, false}, 8 * scale_);
        canvas.fill(scaled(box), Paint::solid(w.key), 8 * scale_);
        const Picture& art = item.picture;
        if (art.rgba && art.width > 0 && art.height > 0) {
            Image image;
            image.width = art.width;
            image.height = art.height;
            image.rgba = *art.rgba;
            canvas.draw(image, scaled(box), 8 * scale_);
        } else {
            label(canvas, item.text, {box.x + 6, box.y, box.w - 12, box.h}, 16, w.dim, Align::Center);
        }
        zones_.push_back({nullptr, scaled(box), i, "fenetre.choisir", ""});
    }
    if (window.selected >= 0 && window.selected < count) {
        const ListItem& item = window.items[static_cast<size_t>(window.selected)];
        const float y = foot - kGap - kText;
        label(canvas, item.text, {area.x, y + 6, area.w, 34}, 22, w.accent, Align::Center);
        label(canvas, item.detail, {area.x, y + 40, area.w, 28}, 17, w.dim, Align::Center);
    }
    const float half = (area.w - kGap) / 2;
    // Gauche et droite : la rangée défile de côté
    for (const int step : {-1, 1}) {
        const Box box{step < 0 ? area.x : area.x + half + kGap, foot, half, kKey};
        key(canvas, box, "", "fenetre.defiler", step, "");
        const float cx = (box.x + box.w / 2) * scale_, cy = (box.y + box.h / 2) * scale_;
        const float d = static_cast<float>(step) * 9 * scale_;
        canvas.polygon({{cx + d, cy}, {cx - d, cy - 12 * scale_}, {cx - d, cy + 12 * scale_}}, Paint::solid(w.text));
    }
}

void View::window(Canvas& canvas, const ScreenState& state) {
    const Window& window = state.window;
    const WindowStyle& w = style_.window;
    zones_.clear();
    canvas.fill(scaled({0, 0, width_, height_}), Paint::solid(w.veil));

    const bool equalizer = window.kind == WindowKind::Equalizer;
    const bool covers = window.kind == WindowKind::Covers;
    const float width = std::min(width_ - 24, window.kind == WindowKind::Keypad ? 380.0f
                                              : equalizer || covers             ? 1180.0f
                                                                                : 720.0f);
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
    if (covers && title.empty()) {
        title = format("@albums", state) + (window.lines.empty() ? "" : "  " + window.lines.front());
    }
    const bool closable =
        window.kind == WindowKind::List || window.kind == WindowKind::TextInput || equalizer || covers;
    const float room = inner - (closable ? 130.0f : 0.0f);
    // Écran étroit : le titre de l'égaliseur tient sur deux lignes, l'appareil en dessous
    const size_t cut = title.find(" · ");
    if (equalizer && inner < 600 && cut != std::string::npos) {
        label(canvas, title.substr(0, cut), {x, y - 4, room, 26}, 20, w.text, Align::Left);
        label(canvas, title.substr(cut + std::string(" · ").size()), {x, y + 22, room, 20}, 14, w.dim, Align::Left);
    } else {
        label(canvas, title, {x, y, room, 40}, 22, w.text, Align::Left);
    }
    if (closable) {
        key(canvas, {x + inner - 120, y, 120, 40}, format("@fenetre_fermer", state), "fenetre.fermer", 0, "");
    }
    y += 40 + kGap;

    if (covers) {
        coversBody(canvas, state, {x, y, inner, bottom - y});
    } else if (window.kind == WindowKind::List) {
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
        const float side = window.eye > 0 ? kKey + 6 : 0.0f;
        const Box field{x, y, inner - side, kKey};
        canvas.fill(scaled(field), Paint::solid(w.key), 10 * scale_);
        label(canvas, window.input + "_", {field.x + 14, field.y, field.w - 28, field.h}, 24, w.accent, Align::Left);
        if (window.eye > 0) {
            eye(canvas, {x + inner - kKey, y, kKey, kKey}, window.eye == 2);
        }
        y += kKey + kGap;
        std::string found = window.loading ? format("@fenetre_attente", state) : std::string();
        if (window.symbols || window.page > 0) {
            // Saisie d'une adresse : l'explication, sur deux lignes au plus, puis l'erreur éventuelle
            const auto font = style_.fonts.find(w.font);
            const TextStyle style{font == style_.fonts.end() ? nullptr : font->second.get(), 17, 0, w.text};
            int shown = 0;
            for (const std::string& paragraph : window.lines) {
                for (const std::string& line : wrap(style, paragraph, inner)) {
                    if (shown < 3) {
                        label(canvas, line, {x, y + static_cast<float>(shown) * 24, inner, 24}, 17, w.text, Align::Center);
                        ++shown;
                    }
                }
            }
        } else {
            if (!window.loading && !window.lines.empty()) {
                found = window.lines.front();
            }
            label(canvas, found, {x, y, inner, 34}, 19, w.text, Align::Center);
        }

        // Clavier calé en bas
        std::vector<std::string> letters = {"1234567890", "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN"};
        if (window.symbols) {
            for (std::string& row : letters) {
                for (char& c : row) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
            }
            letters.push_back(".@-_");
        }
        if (window.page == 1) {
            for (std::string& row : letters) {
                for (char& c : row) {
                    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                }
            }
        } else if (window.page == 3) {
            letters = {"!\"#$%&'()*", "+,-./:;<=>", "?@[\\]^_`{|", "}~"};
        }
        const float rowsCount = static_cast<float>(letters.size()) + 1;
        float top = bottom - rowsCount * kKey - (rowsCount - 1) * kGap;
        const float cell = (inner - 9 * 6) / 10;
        for (const std::string& keys : letters) {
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
        if (window.page > 0) {
            // La touche annonce le clavier suivant
            key(canvas, {x + 4 * part + 12, top, 2 * part + 6, kKey},
                window.page == 1 ? "ABC" : window.page == 2 ? "#+=" : "abc", "fenetre.page", 0, "");
        } else {
            arrow(canvas, {x + 4 * part + 12, top, part, kKey}, true, -1);
            arrow(canvas, {x + 5 * part + 18, top, part, kKey}, false, 1);
        }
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
    } else if (equalizer) {
        equalizerBody(canvas, state, {x, y, inner, bottom - y});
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

void View::equalizerBody(Canvas& canvas, const ScreenState& state, const Box& area) {
    const Window& window = state.window;
    const WindowStyle& w = style_.window;
    const float x = area.x, inner = area.w;

    // Boutons, sur une ligne ou deux selon la largeur
    const struct { const char* text; const char* command; bool lit; } buttons[] = {
        {"@eq_plat", "egaliseur.plat", false},
        {window.enabled ? "@eq_actif" : "@eq_coupe", "egaliseur.actif", window.enabled},
        {"@eq_styles", "egaliseur.styles", !window.choices.empty()},
        {"@eq_lecture", "egaliseur.lire", false},
        {"@eq_enregistrer", "egaliseur.enregistrer", false}};
    const int columns = inner < 600 ? 3 : 5;
    const int lines = (5 + columns - 1) / columns;
    const float cell = (inner - static_cast<float>(columns - 1) * kGap) / static_cast<float>(columns);
    const float foot = area.y + area.h - static_cast<float>(lines) * (kKey + kGap) + kGap;
    for (int i = 0; i < 5; ++i) {
        // Le dernier bouton prend la place qui reste sur sa ligne : « ENREGISTRER » est long
        const float wide = i == 4 ? inner - static_cast<float>(i % columns) * (cell + kGap) : cell;
        const Box box{x + static_cast<float>(i % columns) * (cell + kGap),
                      foot + static_cast<float>(i / columns) * (kKey + kGap), wide, kKey};
        key(canvas, box, format(buttons[i].text, state), buttons[i].command, 0, "");
        if (buttons[i].lit) {
            canvas.fill(scaled({box.x + 14, box.y + box.h - 9, box.w - 28, 3}), Paint::solid(w.accent), 1.5f * scale_);
        }
    }
    label(canvas, window.lines.empty() ? std::string() : window.lines.front(), {x, area.y, inner, 26}, 19,
          w.accent, Align::Center);
    const float top = area.y + 26 + kGap;
    const float height = foot - kGap - top;

    if (!window.choices.empty()) {
        const int count = static_cast<int>(window.choices.size());
        const int half = (count + 1) / 2;
        const float row = std::min(kKey + kGap, height / static_cast<float>(half));
        const float side = (inner - kGap) / 2;
        for (int i = 0; i < count; ++i) {
            key(canvas, {x + static_cast<float>(i / half) * (side + kGap), top + static_cast<float>(i % half) * row,
                         side, row - 6},
                window.choices[static_cast<size_t>(i)], "egaliseur.style", i, "");
        }
        return;
    }

    // Curseurs : sur un écran étroit, deux rangées plutôt que des colonnes trop fines
    const int count = static_cast<int>(window.levels.size());
    const int rows = inner < 31 * 20 ? 2 : 1;
    const int perRow = std::max(1, (count + rows - 1) / rows);
    const float band = inner / static_cast<float>(perRow);
    const float row = height / static_cast<float>(rows);
    for (int i = 0; i < count; ++i) {
        const float left = x + static_cast<float>(i % perRow) * band;
        const Box track{left, top + static_cast<float>(i / perRow) * row + 8, band, row - 34};
        const float ratio = static_cast<float>(window.levels[static_cast<size_t>(i)]) /
                            static_cast<float>(std::max(1, window.range));
        const float middle = track.y + track.h / 2;
        const float knob = middle - std::clamp(ratio, -1.0f, 1.0f) * track.h / 2;
        const float cx = left + band / 2;
        const bool chosen = i == window.selected;
        canvas.fill(scaled({cx - 2, track.y, 4, track.h}), Paint::solid(w.key), 2 * scale_);
        canvas.fill(scaled({left + 2, middle - 0.5f, band - 4, 1}), Paint::solid(w.dim));
        const Color color = !window.enabled ? w.dim : chosen ? w.accent : w.text;
        canvas.fill(scaled({cx - 2, std::min(middle, knob), 4, std::fabs(knob - middle)}), Paint::solid(color));
        const float wide = std::min(24.0f, band - 2);
        canvas.fill(scaled({cx - wide / 2, knob - 6, wide, 12}), Paint::solid(color), 4 * scale_);
        // Fréquences : toutes si elles tiennent, sinon une sur trois
        if ((band >= 30 || i % 3 == 0) && i < static_cast<int>(window.items.size())) {
            label(canvas, window.items[static_cast<size_t>(i)].text, {cx - 24, track.y + track.h + 4, 48, 18}, 12,
                  chosen ? w.accent : w.dim, Align::Center);
        }
        zones_.push_back({nullptr, scaled(track), i, "egaliseur.bande", std::to_string(window.range)});
    }
}

} // namespace cdpstyle
