#include "plugins/common/ui_pack/messages.h"
#include "usb_layout.h"

#include "plugins/common/ui_pack/ui_pack.h"

#include "gles_core/layout_fit.h"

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

bool rectOf(const json& object, const char* key, Rect& out,
            cdp3d::SceneFormat format = cdp3d::kStandardFormat) {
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
    if (v[2] <= 0 || v[3] <= 0 || v[0] < 0 || v[1] < 0 || v[0] + v[2] > format.width ||
        v[1] + v[3] > format.height) {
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
        {"afficheur", Kind::Lcd},   {"file_attente", Kind::Queue}, {"valeur_volume", Kind::VolumeValue}};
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

void FacadeLayout::fitTo(cdp3d::SceneFormat target) {
    std::vector<cdp3d::FitItem> items;
    for (Element& e : elements) {
        items.push_back({&e.rect, e.kind == Kind::Plate || e.kind == Kind::Lcd, e.kind == Kind::Screw});
    }
    // Curseur de volume : sa zone porte la rainure et la touche muet
    if (slider.present()) {
        items.push_back({&slider.zone, true, false});
        for (Rect* r : {&slider.groove, &slider.mute}) {
            if (r->w > 0) {
                items.push_back({r, false, false});
            }
        }
    }
    const cdp3d::SceneFormat base = format;
    cdp3d::fitLayout(items, base, target);
    const float extraX = std::max(0.0f, target.width - base.width);
    controlsSpan.x += extraX / 2;
    displaysSpan.x += extraX / 2;
    format = {std::max(base.width, target.width), std::max(base.height, target.height)};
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

bool parseFacadeLayout(const std::string& source, FacadeLayout& out, std::string& error) {
    out = FacadeLayout();
    json root = json::parse(source, nullptr, false);
    if (!root.is_object() || !root.contains("elements") || !root["elements"].is_array()) {
        error = "usb.json : objet avec une liste « elements » attendu";
        return false;
    }
    // Dimensions de la scène et blocs (scène compacte) ; sans section « scene », format standard
    const json scene = root.value("scene", json::object());
    out.format.width = std::clamp(number(scene, "largeur", out.format.width, 200, cdp3d::kMaxSceneWidth),
                                  200.0f, cdp3d::kMaxSceneWidth);
    out.format.height = std::clamp(number(scene, "hauteur", out.format.height, 100, cdp3d::kMaxStackHeight),
                                   100.0f, cdp3d::kMaxStackHeight);
    const json blocks = root.value("blocs", json::object());
    for (const auto& [key, span] : {std::pair<const char*, BlockSpan*>{"commandes", &out.controlsSpan},
                                    std::pair<const char*, BlockSpan*>{"afficheurs", &out.displaysSpan}}) {
        const auto it = blocks.find(key);
        if (it != blocks.end() && it->is_array() && it->size() == 2 && (*it)[0].is_number() &&
            (*it)[1].is_number()) {
            span->x = std::clamp((*it)[0].get<float>(), 0.0f, out.format.width);
            span->width = std::clamp((*it)[1].get<float>(), 0.0f, out.format.width - span->x);
        }
    }
    colorOf(root.value("couleurs", json::object()), "afficheur", out.lcdColor);
    colorOf(root.value("couleurs", json::object()), "accent", out.accent);
    colorOf(root.value("couleurs", json::object()), "erreur", out.error);

    const json lcd = root.value("afficheur", json::object());
    // Le code ne porte aucune valeur par défaut de l'afficheur : tout vient du pack
    for (const char* name : {"marge", "ligne_etat", "ligne_texte", "ligne_bas", "zone_bas", "colonnes", "rangees"}) {
        if (!lcd.contains(name)) {
            error = std::string("usb.json : /afficheur/") + name + " manquant";
            return false;
        }
    }
    for (const char* name : {"ligne_etat", "ligne_texte", "ligne_bas"}) {
        if (!lcd[name].is_object() || !lcd[name].contains("y") || !lcd[name].contains("point")) {
            error = std::string("usb.json : /afficheur/") + name + " : y et point obligatoires";
            return false;
        }
    }
    out.lcd.margin = number(lcd, "marge", out.lcd.margin, 0, 120);
    out.lcd.state = lineOf(lcd, "ligne_etat", out.lcd.state);
    out.lcd.text = lineOf(lcd, "ligne_texte", out.lcd.text);
    out.lcd.bottom = lineOf(lcd, "ligne_bas", out.lcd.bottom);
    rectOf(lcd, "zone_bas", out.lcd.bottomZone);
    // Afficheur riche (Android)
    const auto rich = lcd.find("riche");
    if (rich != lcd.end() && rich->is_object()) {
        out.lcd.rich = true;
        out.lcd.textLeft = number(*rich, "texte_x", 0, 0, 800);
        out.lcd.artist = lineOf(*rich, "artiste", out.lcd.artist);
        out.lcd.title = lineOf(*rich, "titre", out.lcd.title);
        out.lcd.album = lineOf(*rich, "album", out.lcd.album);
        out.lcd.tags = lineOf(*rich, "tags", out.lcd.tags);
        rectOf(*rich, "spectre", out.lcd.spectrum, out.format);
        rectOf(*rich, "progression", out.lcd.progress, out.format);
        out.lcd.progressY = number(*rich, "temps_y", 0, 0, 1000);
    }
    out.lcd.columns = static_cast<int>(number(lcd, "colonnes", 0, 4, 32));
    out.lcd.rows = static_cast<int>(number(lcd, "rangees", 0, 4, 32));

    const json slider = root.value("curseur_volume", json::object());
    rectOf(slider, "zone", out.slider.zone, out.format);
    rectOf(slider, "rainure", out.slider.groove, out.format);
    rectOf(slider, "muet", out.slider.mute, out.format);
    // « muet » : null = pas de touche sous le curseur (format compact : la touche est dans la
    // rangée des commandes)
    const auto mute = slider.find("muet");
    if (mute != slider.end() && mute->is_null()) {
        out.slider.mute = {0, 0, 0, 0};
    }
    if (out.slider.present() && !slider.contains("poignee")) {
        error = "usb.json : /curseur_volume/poignee manquant";
        return false;
    }
    const auto knob = slider.find("poignee");
    if (knob != slider.end() && knob->is_array() && knob->size() == 2 && (*knob)[0].is_number() &&
        (*knob)[1].is_number()) {
        out.slider.knobWidth = std::clamp((*knob)[0].get<float>(), 8.0f, 120.0f);
        out.slider.knobHeight = std::clamp((*knob)[1].get<float>(), 4.0f, 60.0f);
    }

    out.slider.rotaryDiameter = static_cast<float>(number(slider, "rotatif_diametre", 0, 0, 200));
    out.slider.rotaryHeight = static_cast<float>(number(slider, "rotatif_hauteur", 0, 0, 60));
    out.slider.rotaryFinishes.clear();
    const auto finishes = slider.find("rotatif_finitions");
    if (finishes != slider.end() && finishes->is_array()) {
        for (const json& name : *finishes) {
            if (name.is_string()) {
                out.slider.rotaryFinishes.push_back(name.get<std::string>());
            }
        }
    }

    const json sequence = root.value("sequence", json::object());
    const json key = root.value("cle", json::object());
    // Aucune valeur par défaut dans le code : toute clé manquante est une erreur
    for (const char* name : {"recul_ms", "apparition_ms", "approche_ms", "insertion_ms", "retour_ms",
                             "extraction_ms", "eloignement_ms", "rotation_y_deg", "rotation_x_deg",
                             "distance_depart_mm", "distance_approche_mm", "enfoncement_mm",
                             "depassement_mm", "arc_mm", "clic"}) {
        if (!sequence.contains(name)) {
            error = std::string("usb.json : /sequence/") + name + " manquant";
            return false;
        }
    }
    for (const char* name : {"longueur_mm", "largeur_mm", "epaisseur_mm", "connecteur_longueur_mm",
                             "connecteur_largeur_mm", "connecteur_epaisseur_mm", "led_mm",
                             "port_largeur_mm", "port_hauteur_mm", "port_profondeur_mm"}) {
        if (!key.contains(name)) {
            error = std::string("usb.json : /cle/") + name + " manquant";
            return false;
        }
    }
    KeySequenceConfig& s = out.sequence;
    s.recoilMs = number(sequence, "recul_ms", s.recoilMs, 0, 5000);
    s.appearMs = number(sequence, "apparition_ms", s.appearMs, 0, 5000);
    s.approachMs = number(sequence, "approche_ms", s.approachMs, 0, 5000);
    s.insertMs = number(sequence, "insertion_ms", s.insertMs, 0, 5000);
    s.returnMs = number(sequence, "retour_ms", s.returnMs, 0, 5000);
    s.extractMs = number(sequence, "extraction_ms", s.extractMs, 0, 5000);
    s.awayMs = number(sequence, "eloignement_ms", s.awayMs, 0, 5000);
    s.yawDeg = number(sequence, "rotation_y_deg", s.yawDeg, -80, 80);
    s.pitchDeg = number(sequence, "rotation_x_deg", s.pitchDeg, -80, 80);
    s.startDistanceMm = number(sequence, "distance_depart_mm", s.startDistanceMm, 20, 400);
    s.approachDistanceMm = number(sequence, "distance_approche_mm", s.approachDistanceMm, 0, 50);
    s.insertDepthMm = number(sequence, "enfoncement_mm", s.insertDepthMm, 1, 13);
    s.overshootMm = number(sequence, "depassement_mm", s.overshootMm, 0, 2);
    s.arcMm = number(sequence, "arc_mm", s.arcMm, 0, 40);
    s.clickAt = number(sequence, "clic", s.clickAt, 0.1f, 0.9f);
    s.bodyLengthMm = number(key, "longueur_mm", s.bodyLengthMm, 10, 100);
    s.bodyWidthMm = number(key, "largeur_mm", s.bodyWidthMm, 5, 40);
    s.bodyThicknessMm = number(key, "epaisseur_mm", s.bodyThicknessMm, 3, 20);
    s.connectorLengthMm = number(key, "connecteur_longueur_mm", s.connectorLengthMm, 5, 20);
    s.connectorWidthMm = number(key, "connecteur_largeur_mm", s.connectorWidthMm, 5, 20);
    s.connectorThicknessMm = number(key, "connecteur_epaisseur_mm", s.connectorThicknessMm, 2, 8);
    s.ledDiameterMm = number(key, "led_mm", s.ledDiameterMm, 0.5f, 6);
    s.portWidthMm = number(key, "port_largeur_mm", s.portWidthMm, 6, 25);
    s.portHeightMm = number(key, "port_hauteur_mm", s.portHeightMm, 3, 10);
    s.portDepthMm = number(key, "port_profondeur_mm", s.portDepthMm, 5, 20);
    // Le connecteur doit entrer dans le port, et son enfoncement y tenir
    if (s.connectorWidthMm > s.portWidthMm || s.connectorThicknessMm > s.portHeightMm ||
        s.insertDepthMm + s.overshootMm > s.portDepthMm) {
        error = "usb.json : le connecteur ne tient pas dans le port";
        return false;
    }

    for (const json& item : root["elements"]) {
        Element e;
        if (!item.is_object() || !kindOf(text(item, "type"), e.kind) ||
            !rectOf(item, "rect", e.rect, out.format)) {
            error = "usb.json : élément invalide (« " + text(item, "id", "?") + " »)";
            return false;
        }
        e.id = text(item, "id");
        e.radius = number(item, "rayon", 0, 0, 100);
        e.command = text(item, "commande");
        e.icon = text(item, "icone");
        e.text = cdpack::resolveText(text(item, "texte"));
        e.role = text(item, "role");
        const std::string block = text(item, "bloc");
        e.block = block == "commandes" ? Block::Controls
                  : block == "afficheurs" ? Block::Displays : Block::None;
        e.size = number(item, "taille", 12, 6, 60);
        e.spacing = number(item, "espacement", 0, 0, 20);
        const std::string align = text(item, "alignement");
        e.align = align == "gauche" ? 1 : align == "droite" ? 2 : 0;
        e.rows = static_cast<int>(number(item, "lignes", 0, 0, 20));
        if (e.id.empty() || out.find(e.id)) {
            error = "usb.json : identifiant vide ou en double (« " + e.id + " »)";
            return false;
        }
        out.elements.push_back(std::move(e));
    }
    // Le port n'existe que sur les façades à plaque (pas sur Android, qui n'a pas de clé à insérer)
    for (Kind needed : {Kind::Lcd, Kind::Cover}) {
        if (!out.first(needed)) {
            error = "usb.json : pochette et afficheur sont obligatoires";
            return false;
        }
    }
    error.clear();
    return true;
}

void applyFinishControls(FacadeLayout& layout, const std::string& finishName) {
    SliderLayout& slider = layout.slider;
    slider.rotary = false;
    if (!slider.present() || slider.rotaryDiameter <= 0 ||
        std::find(slider.rotaryFinishes.begin(), slider.rotaryFinishes.end(), finishName) ==
            slider.rotaryFinishes.end()) {
        return;
    }
    const float cx = slider.zone.cx();
    const float cy = slider.zone.cy();
    slider.zone = {cx - slider.rotaryDiameter / 2, cy - slider.rotaryDiameter / 2,
                   slider.rotaryDiameter, slider.rotaryDiameter};
    slider.rotary = true;
}

void swapBlocks(FacadeLayout& layout) {
    const cdp3d::BlockSwap plan = cdp3d::planBlockSwap(layout.controlsSpan, layout.displaysSpan);
    if (!plan.valid) {
        return;
    }
    for (Element& e : layout.elements) {
        if (e.block == Block::Controls) {
            e.rect.x += plan.controlsShift;
        } else if (e.block == Block::Displays) {
            e.rect.x += plan.displaysShift;
        }
    }
    // Curseur de volume : dans le bloc afficheurs
    layout.slider.zone.x += plan.displaysShift;
    layout.slider.groove.x += plan.displaysShift;
    layout.slider.mute.x += plan.displaysShift;
    layout.controlsSpan = plan.controls;
    layout.displaysSpan = plan.displays;
}

const std::string& builtInCompactLayoutJson() {
    return cdpack::sharedTextRef("appareils/usb/compact.json");
}

const std::string& builtInLayoutJson() {
    return cdpack::sharedTextRef("appareils/usb/standard.json");
}

const std::string& builtInPortraitLayoutJson() {
    return cdpack::sharedTextRef("appareils/usb/portrait.json");
}

const std::string& builtInWideLayoutJson() {
    return cdpack::sharedTextRef("appareils/usb/wide.json");
}

} // namespace usbsurf
