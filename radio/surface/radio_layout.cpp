#include "plugins/common/ui_pack/messages.h"
#include "radio_layout.h"

#include "plugins/common/ui_pack/ui_pack.h"

#include "gles_core/layout_fit.h"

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

// Chaque réglage d'un afficheur ou d'un cadran est obligatoire : le code n'en porte aucun
bool need(const json& object, const char* key, float& out, float low, float high, const char* where,
          std::string& error) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) {
        error = std::string("webradio.json : ") + where + "/" + key + " manquant ou non numérique";
        return false;
    }
    out = std::clamp(it->get<float>(), low, high);
    return true;
}

bool readLcd(const json& value, LcdLayout& lcd, std::string& error) {
    float columns = 0;
    float rows = 0;
    if (!need(value, "marge", lcd.margin, 0, 200, "lcd", error) ||
        !need(value, "colonnes", columns, 1, 32, "lcd", error) ||
        !need(value, "segments", rows, 1, 32, "lcd", error)) {
        return false;
    }
    lcd.columns = static_cast<int>(columns);
    lcd.rows = static_cast<int>(rows);
    lcd.state = number(value, "etat", lcd.state);
    lcd.name = number(value, "nom", lcd.name);
    lcd.title = number(value, "titre", lcd.title);
    lcd.buffer = number(value, "tampon", lcd.buffer);
    lcd.details = number(value, "details", lcd.details);
    lcd.textLeft = number(value, "texte_x", lcd.textLeft);
    lcd.title2 = number(value, "titre2", lcd.title2);
    float r[4];
    if (numbers(value, "analyseur", 4, r)) {
        lcd.analyzer = {r[0], r[1], r[2], r[3]};
    }
    if (numbers(value, "signal", 4, r)) {
        lcd.signal = {r[0], r[1], r[2], r[3]};
    }
    const auto dots = value.find("points");
    const json none = json::object();
    const json& points = dots != value.end() && dots->is_object() ? *dots : none;
    // Le point (taille de la grille) d'une ligne est obligatoire quand la ligne existe
    struct Line { float y; const char* key; float& dot; };
    for (const Line& line : {Line{lcd.state, "etat", lcd.stateDot}, Line{lcd.name, "nom", lcd.nameDot},
                             Line{lcd.title, "titre", lcd.titleDot}, Line{lcd.details, "details", lcd.detailsDot}}) {
        if (line.y >= 0 && !need(points, line.key, line.dot, 0.5f, 12, "lcd/points", error)) {
            return false;
        }
    }
    return true;
}

bool readDial(const json& value, DialLayout& dial, std::string& error) {
    float tick[2];
    float needle[2];
    if (!need(value, "genres", dial.genres, -1024, 2048, "cadran", error) ||
        !need(value, "numeros", dial.numbers, -1024, 2048, "cadran", error) ||
        !numbers(value, "graduation", 2, tick) || !numbers(value, "aiguille", 2, needle)) {
        if (error.empty()) {
            error = "webradio.json : cadran/graduation et cadran/aiguille sont obligatoires";
        }
        return false;
    }
    dial.tickTop = tick[0];
    dial.tickBottom = tick[1];
    dial.needleTop = needle[0];
    dial.needleBottom = needle[1];
    return true;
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

void FacadeLayout::fitTo(cdp3d::SceneFormat target) {
    std::vector<cdp3d::FitItem> items;
    for (Element& e : elements) {
        items.push_back({&e.rect, e.kind == Kind::Plate || e.kind == Kind::Lcd, e.kind == Kind::Screw});
    }
    const cdp3d::SceneFormat base = format;
    cdp3d::fitLayout(items, base, target);
    const float extraX = std::max(0.0f, target.width - base.width);
    controlsSpan.x += extraX / 2;
    displaysSpan.x += extraX / 2;
    format = {std::max(base.width, target.width), std::max(base.height, target.height)};
    popups = popupsFor(*this);
}

void FacadeLayout::removeCommands(const std::vector<std::string>& commands) {
    elements.erase(std::remove_if(elements.begin(), elements.end(),
                                  [&](const Element& e) {
                                      return !e.command.empty() &&
                                             std::find(commands.begin(), commands.end(), e.command) !=
                                                 commands.end();
                                  }),
                   elements.end());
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
    // Scène plus haute que large : format portrait
    if (layout.format.height > layout.format.width) {
        return portraitPopups(layout.format);
    }
    // Format large d'Android (téléphone en travers) : un panneau sur toute la scène
    if (layout.displaysSpan.width <= 0 && layout.format.height < 450.0f) {
        return widePopups(layout.format);
    }
    const Element* lcd = layout.first(Kind::Lcd);
    if (!lcd || layout.displaysSpan.width <= 0) {
        // Mise en page standard, éventuellement étendue : popups centrées dans la scène
        return shiftedPopups(PopupLayout(), (layout.format.width - cdp3d::kStandardFormat.width) / 2,
                             (layout.format.height - cdp3d::kStandardFormat.height) / 2);
    }
    return compactPopups(lcd->rect, layout.format.height);
}

const std::string& builtInCompactLayoutJson() {
    return cdpack::sharedTextRef("appareils/tuner/compact.json");
}

const std::string& builtInLayoutJson() {
    return cdpack::sharedTextRef("appareils/tuner/standard.json");
}

const std::string& builtInPortraitLayoutJson() {
    return cdpack::sharedTextRef("appareils/tuner/portrait.json");
}

const std::string& builtInWideLayoutJson() {
    return cdpack::sharedTextRef("appareils/tuner/wide.json");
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
        element.text = cdpack::resolveText(text(value, "texte"));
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
                      : led == "tuile" ? LedPlace::Tile
                                       : LedPlace::None;
        element.dot = flag(value, "pastille");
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
        if (element.kind == Kind::Lcd && !readLcd(value, out.lcd, error)) {
            return false;
        }
        if (element.kind == Kind::Dial && !readDial(value, out.dial, error)) {
            return false;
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
