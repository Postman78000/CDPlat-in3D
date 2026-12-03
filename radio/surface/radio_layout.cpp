#include "radio_layout.h"

#include "radio_compact_embedded.h"
#include "radio_embedded.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>

namespace radio3d {

namespace {

using json = nlohmann::json;

float number(const json& object, const char* key, float fallback, float low = -1024,
             float high = 2048) {
    const auto it = object.find(key);
    return it != object.end() && it->is_number()
               ? std::clamp(it->get<float>(), low, high)
               : fallback;
}

std::string text(const json& object, const char* key, const std::string& fallback = {}) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
}

bool flag(const json& object, const char* key) {
    const auto it = object.find(key);
    return it != object.end() && it->is_boolean() && it->get<bool>();
}

bool numbers(const json& object, const char* key, size_t count, float* out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array() || it->size() != count) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        if (!(*it)[i].is_number()) {
            return false;
        }
        out[i] = (*it)[i].get<float>();
    }
    return true;
}

bool color(const json& object, const char* key, Rgb& out) {
    const std::string value = text(object, key);
    if (value.size() != 7 || value[0] != '#') {
        return false;
    }
    char* end = nullptr;
    const long rgb = std::strtol(value.c_str() + 1, &end, 16);
    if (!end || *end != '\0') {
        return false;
    }
    out = Rgb::bytes(static_cast<int>(rgb >> 16) & 255, static_cast<int>(rgb >> 8) & 255,
                     static_cast<int>(rgb) & 255);
    return true;
}

// Rectangle ramené dans la scène
Rect bounded(float x, float y, float w, float h, cdp3d::SceneFormat format) {
    w = std::clamp(w, 1.0f, format.width);
    h = std::clamp(h, 1.0f, format.height);
    return {std::clamp(x, 0.0f, format.width - w), std::clamp(y, 0.0f, format.height - h), w, h};
}

bool kindOf(const std::string& name, Kind& out) {
    static const std::map<std::string, Kind> kinds = {
        {"touche", Kind::Key},
        {"touche_memoire", Kind::PresetKey},
        {"bouton_rotatif", Kind::Knob},
        {"bouton_rond", Kind::RoundButton},
        {"voyant", Kind::Led},
        {"barre_voyants", Kind::LedBar},
        {"lcd", Kind::Lcd},
        {"logo", Kind::Logo},
        {"vu_metre", Kind::VuMeter},
        {"cadran", Kind::Dial},
        {"gravure", Kind::Engraving},
        {"plaque", Kind::Plate},
        {"vis", Kind::Screw},
        {"indicateur_reseau", Kind::Network},
        {"indicateur_flux", Kind::StreamFlags},
        {"valeur_volume", Kind::VolumeValue},
        {"curseur_volume", Kind::Slider}};
    const auto it = kinds.find(name);
    if (it == kinds.end()) {
        return false;
    }
    out = it->second;
    return true;
}

void readLcd(const json& value, LcdLayout& lcd) {
    lcd.margin = number(value, "marge", lcd.margin, 0, 200);
    lcd.state = number(value, "etat", lcd.state);
    lcd.name = number(value, "nom", lcd.name);
    lcd.title = number(value, "titre", lcd.title);
    lcd.buffer = number(value, "tampon", lcd.buffer);
    lcd.details = number(value, "details", lcd.details);
    float r[4];
    if (numbers(value, "analyseur", 4, r)) {
        lcd.analyzer = {r[0], r[1], r[2], r[3]};
    }
    if (numbers(value, "signal", 4, r)) {
        lcd.signal = {r[0], r[1], r[2], r[3]};
    }
    lcd.columns = static_cast<int>(number(value, "colonnes", 20, 1, 32));
    lcd.rows = static_cast<int>(number(value, "segments", 20, 1, 32));
    const auto dots = value.find("points");
    if (dots != value.end() && dots->is_object()) {
        lcd.stateDot = number(*dots, "etat", lcd.stateDot, 0.5f, 12);
        lcd.nameDot = number(*dots, "nom", lcd.nameDot, 0.5f, 12);
        lcd.titleDot = number(*dots, "titre", lcd.titleDot, 0.5f, 12);
        lcd.detailsDot = number(*dots, "details", lcd.detailsDot, 0.5f, 12);
    }
}

} // namespace

const Element* FacadeLayout::find(const std::string& id) const {
    for (const Element& element : elements) {
        if (element.id == id) {
            return &element;
        }
    }
    return nullptr;
}

const Element* FacadeLayout::first(Kind kind) const {
    for (const Element& element : elements) {
        if (element.kind == kind) {
            return &element;
        }
    }
    return nullptr;
}

std::vector<const Element*> FacadeLayout::controls() const {
    std::vector<const Element*> out;
    for (const Element& element : elements) {
        if (element.kind == Kind::Key || element.kind == Kind::PresetKey ||
            element.kind == Kind::Knob || element.kind == Kind::RoundButton ||
            element.kind == Kind::Slider) {
            out.push_back(&element);
        }
    }
    return out;
}

void swapBlocks(FacadeLayout& layout) {
    const cdp3d::BlockSwap plan = cdp3d::planBlockSwap(layout.controlsSpan, layout.displaysSpan);
    if (!plan.valid) {
        return;
    }
    for (Element& element : layout.elements) {
        if (element.block == Block::Controls) {
            element.rect.x += plan.controlsShift;
        } else if (element.block == Block::Displays) {
            element.rect.x += plan.displaysShift;
        }
    }
    layout.controlsSpan = plan.controls;
    layout.displaysSpan = plan.displays;
    layout.popups = popupsFor(layout);
}

PopupLayout popupsFor(const FacadeLayout& layout) {
    const Element* lcd = layout.first(Kind::Lcd);
    if (!lcd || layout.displaysSpan.width <= 0) {
        return PopupLayout();
    }
    return compactPopups(lcd->rect, layout.format.height);
}

const std::string& builtInCompactLayoutJson() {
    static const std::string content(reinterpret_cast<const char*>(embedded::kCompactLayoutJson),
                                     sizeof(embedded::kCompactLayoutJson));
    return content;
}

const std::string& builtInLayoutJson() {
    static const std::string content(reinterpret_cast<const char*>(embedded::kLayoutJson),
                                     sizeof(embedded::kLayoutJson));
    return content;
}

bool parseFacadeLayout(const std::string& source, int facade, FacadeLayout& out,
                       std::string& error) {
    const json root = json::parse(source, nullptr, false);
    const std::string key = std::to_string(facade);
    if (!root.is_object() || !root.contains("facades") || !root["facades"].is_object() ||
        !root["facades"].contains(key)) {
        error = "webradio.json : façade " + key + " absente ou JSON invalide";
        return false;
    }
    const json& section = root["facades"][key];
    const auto elements = section.find("elements");
    if (!section.is_object() || elements == section.end() || !elements->is_object()) {
        error = "webradio.json : façade " + key + " sans éléments";
        return false;
    }
    out = FacadeLayout();
    out.number = facade;
    // Dimensions de la scène et blocs (scène compacte) : section « scene » et « blocs » de la
    // façade, à défaut du fichier ; sans elles, format standard
    for (const json* node : {&root, &section}) {
        const json scene = node->value("scene", json::object());
        out.format.width = std::clamp(number(scene, "largeur", out.format.width, 200, cdp3d::kMaxSceneWidth),
                                      200.0f, cdp3d::kMaxSceneWidth);
        out.format.height = std::clamp(number(scene, "hauteur", out.format.height, 100, cdp3d::kMaxStackHeight),
                                       100.0f, cdp3d::kMaxStackHeight);
        const json blocks = node->value("blocs", json::object());
        for (const auto& [name, span] : {std::pair<const char*, BlockSpan*>{"commandes", &out.controlsSpan},
                                         std::pair<const char*, BlockSpan*>{"afficheurs", &out.displaysSpan}}) {
            float v[2];
            if (numbers(blocks, name, 2, v)) {
                span->x = std::clamp(v[0], 0.0f, out.format.width);
                span->width = std::clamp(v[1], 0.0f, out.format.width - span->x);
            }
        }
    }
    color(section, "lcd_couleur", out.lcdColor);
    color(section, "accent", out.accent);
    out.originalFinish = text(section, "finition_origine", out.originalFinish);
    for (const auto& [id, value] : elements->items()) {
        Element element;
        element.id = id;
        if (!value.is_object() || !kindOf(text(value, "type"), element.kind)) {
            error = "webradio.json : type inconnu pour " + id;
            return false;
        }
        float r[4];
        if (numbers(value, "rect", 4, r)) {
            element.rect = bounded(r[0], r[1], r[2], r[3], out.format);
        } else if (numbers(value, "cercle", 3, r)) {
            element.radius = std::clamp(r[2], 1.0f, 200.0f);
            element.rect = bounded(r[0] - element.radius, r[1] - element.radius,
                                   2 * element.radius, 2 * element.radius, out.format);
        } else {
            error = "webradio.json : ni rectangle ni cercle pour " + id;
            return false;
        }
        element.command = text(value, "commande");
        element.icon = text(value, "icone");
        element.text = text(value, "texte");
        element.role = text(value, "role");
        element.value = text(value, "valeur");
        element.size = number(value, "taille", element.size, 4, 80);
        element.spacing = number(value, "espacement", element.spacing, 0, 40);
        const std::string align = text(value, "alignement");
        element.align = align == "gauche" ? Align::Left
                        : align == "droite" ? Align::Right
                                            : Align::Center;
        const std::string led = text(value, "voyant");
        element.led = led == "gauche"  ? LedPlace::Left
                      : led == "haut"  ? LedPlace::Top
                      : led == "barre" ? LedPlace::Bar
                                       : LedPlace::None;
        element.legend = flag(value, "legende");
        element.mark = text(value, "repere") == "point" ? Mark::Dot : Mark::Line;
        element.hasColor = color(value, "couleur", element.color) ||
                           color(value, "couleur_repere", element.color) ||
                           color(value, "led", element.color);
        element.height = number(value, "hauteur", element.height, 2, 40);
        element.emissive = flag(value, "emissif");
        element.layer = static_cast<int>(number(value, "couche", 0, 0, 1));
        const std::string block = text(value, "bloc");
        element.block = block == "commandes" ? Block::Controls
                        : block == "afficheurs" ? Block::Displays : Block::None;
        element.segments = static_cast<int>(number(value, "segments", 8, 1, 32));
        if (element.kind == Kind::Lcd) {
            readLcd(value, out.lcd);
        } else if (element.kind == Kind::Dial) {
            DialLayout& dial = out.dial;
            dial.genres = number(value, "genres", dial.genres);
            dial.numbers = number(value, "numeros", dial.numbers);
            if (numbers(value, "graduation", 2, r)) {
                dial.tickTop = r[0];
                dial.tickBottom = r[1];
            }
            if (numbers(value, "aiguille", 2, r)) {
                dial.needleTop = r[0];
                dial.needleBottom = r[1];
            }
        }
        out.elements.push_back(std::move(element));
    }
    if (!out.first(Kind::Lcd)) {
        error = "webradio.json : façade " + key + " sans afficheur";
        return false;
    }
    out.popups = popupsFor(out);
    return true;
}

} // namespace radio3d
