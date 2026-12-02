#include "usb_layout.h"

#include "usb_embedded.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <map>

namespace usbsurf {

namespace {

using json = nlohmann::json;

float number(const json& object, const char* key, float fallback, float low = -1024,
             float high = 2048) {
    const auto it = object.find(key);
    return it != object.end() && it->is_number() ? std::clamp(it->get<float>(), low, high) : fallback;
}

std::string text(const json& object, const char* key, const std::string& fallback = {}) {
    const auto it = object.find(key);
    return it != object.end() && it->is_string() ? it->get<std::string>() : fallback;
}

bool rectOf(const json& object, const char* key, Rect& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array() || it->size() != 4) {
        return false;
    }
    float v[4];
    for (size_t i = 0; i < 4; ++i) {
        if (!(*it)[i].is_number()) {
            return false;
        }
        v[i] = (*it)[i].get<float>();
    }
    // Hors de la scène : refusé (le fichier est de confiance, mais une faute de
    // frappe ne doit pas produire une façade invisible)
    if (v[2] <= 0 || v[3] <= 0 || v[0] < 0 || v[1] < 0 || v[0] + v[2] > cdp3d::kSceneWidth ||
        v[1] + v[3] > cdp3d::kSceneHeight) {
        return false;
    }
    out = {v[0], v[1], v[2], v[3]};
    return true;
}

bool colorOf(const json& object, const char* key, Rgb& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_array() || it->size() != 3) {
        return false;
    }
    int v[3];
    for (size_t i = 0; i < 3; ++i) {
        if (!(*it)[i].is_number_integer()) {
            return false;
        }
        v[i] = std::clamp((*it)[i].get<int>(), 0, 255);
    }
    out = Rgb::bytes(v[0], v[1], v[2]);
    return true;
}

bool kindOf(const std::string& name, Kind& out) {
    static const std::map<std::string, Kind> kinds = {
        {"plaque", Kind::Plate},    {"vis", Kind::Screw},     {"nom_cle", Kind::KeyName},
        {"port", Kind::Port},       {"voyant", Kind::Led},    {"gravure", Kind::Engraving},
        {"touche_mode", Kind::ModeKey}, {"touche", Kind::Key}, {"pochette", Kind::Cover},
        {"afficheur", Kind::Lcd}};
    const auto it = kinds.find(name);
    if (it == kinds.end()) {
        return false;
    }
    out = it->second;
    return true;
}

LcdLine lineOf(const json& object, const char* key, LcdLine fallback) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_object()) {
        return fallback;
    }
    return {number(*it, "y", fallback.y, 0, 284), number(*it, "point", fallback.dot, 1, 8)};
}

} // namespace

const Element* FacadeLayout::find(const std::string& id) const {
    for (const Element& e : elements) {
        if (e.id == id) {
            return &e;
        }
    }
    return nullptr;
}

const Element* FacadeLayout::first(Kind kind) const {
    for (const Element& e : elements) {
        if (e.kind == kind) {
            return &e;
        }
    }
    return nullptr;
}

const Element* FacadeLayout::byCommand(const std::string& command) const {
    for (const Element& e : elements) {
        if (!e.command.empty() && e.command == command) {
            return &e;
        }
    }
    return nullptr;
}

std::vector<const Element*> FacadeLayout::controls() const {
    std::vector<const Element*> out;
    for (const Element& e : elements) {
        if (e.kind == Kind::Key || e.kind == Kind::ModeKey) {
            out.push_back(&e);
        }
    }
    return out;
}

bool parseFacadeLayout(const std::string& source, FacadeLayout& out, std::string& error) {
    out = FacadeLayout();
    json root = json::parse(source, nullptr, false);
    if (!root.is_object() || !root.contains("elements") || !root["elements"].is_array()) {
        error = "usb.json : objet avec une liste « elements » attendu";
        return false;
    }
    colorOf(root.value("couleurs", json::object()), "afficheur", out.lcdColor);
    colorOf(root.value("couleurs", json::object()), "accent", out.accent);
    colorOf(root.value("couleurs", json::object()), "erreur", out.error);

    const json lcd = root.value("afficheur", json::object());
    out.lcd.margin = number(lcd, "marge", out.lcd.margin, 0, 120);
    out.lcd.state = lineOf(lcd, "ligne_etat", out.lcd.state);
    out.lcd.text = lineOf(lcd, "ligne_texte", out.lcd.text);
    out.lcd.bottom = lineOf(lcd, "ligne_bas", out.lcd.bottom);
    rectOf(lcd, "zone_bas", out.lcd.bottomZone);
    out.lcd.columns = static_cast<int>(number(lcd, "colonnes", 14, 4, 32));
    out.lcd.rows = static_cast<int>(number(lcd, "rangees", 12, 4, 32));

    const json slider = root.value("curseur_volume", json::object());
    rectOf(slider, "zone", out.slider.zone);
    rectOf(slider, "rainure", out.slider.groove);
    rectOf(slider, "muet", out.slider.mute);
    const auto knob = slider.find("poignee");
    if (knob != slider.end() && knob->is_array() && knob->size() == 2 && (*knob)[0].is_number() &&
        (*knob)[1].is_number()) {
        out.slider.knobWidth = std::clamp((*knob)[0].get<float>(), 8.0f, 120.0f);
        out.slider.knobHeight = std::clamp((*knob)[1].get<float>(), 4.0f, 60.0f);
    }

    for (const json& item : root["elements"]) {
        Element e;
        if (!item.is_object() || !kindOf(text(item, "type"), e.kind) ||
            !rectOf(item, "rect", e.rect)) {
            error = "usb.json : élément invalide (« " + text(item, "id", "?") + " »)";
            return false;
        }
        e.id = text(item, "id");
        e.radius = number(item, "rayon", 0, 0, 100);
        e.command = text(item, "commande");
        e.icon = text(item, "icone");
        e.text = text(item, "texte");
        e.role = text(item, "role");
        e.size = number(item, "taille", 12, 6, 60);
        e.spacing = number(item, "espacement", 0, 0, 20);
        if (e.id.empty() || out.find(e.id)) {
            error = "usb.json : identifiant vide ou en double (« " + e.id + " »)";
            return false;
        }
        out.elements.push_back(std::move(e));
    }
    for (Kind needed : {Kind::Plate, Kind::Lcd, Kind::Cover, Kind::Port}) {
        if (!out.first(needed)) {
            error = "usb.json : plaque, port, pochette et afficheur sont obligatoires";
            return false;
        }
    }
    error.clear();
    return true;
}

const std::string& builtInLayoutJson() {
    static const std::string json(reinterpret_cast<const char*>(embedded::kLayoutJson),
                                  sizeof(embedded::kLayoutJson));
    return json;
}

} // namespace usbsurf
