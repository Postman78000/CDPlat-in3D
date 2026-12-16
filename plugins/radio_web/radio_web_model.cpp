#include "plugins/common/ui_pack/messages.h"
#include "radio_web_model.h"

#include "radio/surface/lcd_content.h"
#include "radio/surface/radio_popup.h"
#include "radio/surface/vu_scale.h"

#include <cstdio>

namespace radio2d {

using radio3d::Kind;
using webradio::RadioInput;

namespace {

const char* kindName(Kind kind) {
    switch (kind) {
        case Kind::Key: return "key";
        case Kind::PresetKey: return "preset";
        case Kind::Knob: return "knob";
        case Kind::RoundButton: return "round";
        case Kind::Led: return "led";
        case Kind::LedBar: return "ledbar";
        case Kind::Lcd: return "lcd";
        case Kind::Logo: return "logo";
        case Kind::VuMeter: return "vu";
        case Kind::Dial: return "dial";
        case Kind::Engraving: return "engraving";
        case Kind::Plate: return "plate";
        case Kind::Screw: return "screw";
        case Kind::Network: return "network";
        case Kind::StreamFlags: return "flags";
        case Kind::VolumeValue: return "volume";
        case Kind::Slider: return "slider";
    }
    return "";
}

std::string hex(const radio3d::Rgb& c) {
    const auto byte = [](float v) { return static_cast<int>(v * 255.0f + 0.5f); };
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b));
    return text;
}

nlohmann::json rect(const radio3d::Rect& r) { return {r.x, r.y, r.w, r.h}; }

} // namespace

RadioWebModel::RadioWebModel(radio3d::FacadeLayout layout, std::string finish)
    : layout_(std::move(layout)), finish_(std::move(finish)), interaction_(layout_) {}

std::string RadioWebModel::layoutJson() const {
    nlohmann::json elements = nlohmann::json::array();
    for (const radio3d::Element& e : layout_.elements) {
        nlohmann::json item = {
            {"id", e.id},         {"kind", kindName(e.kind)}, {"rect", rect(e.rect)},
            {"radius", e.radius}, {"command", e.command},     {"icon", e.icon},
            {"text", e.text},     {"role", e.role},           {"value", e.value},
            {"size", e.size},     {"spacing", e.spacing},     {"layer", e.layer},
            {"legend", e.legend}, {"segments", e.segments},
            {"align", e.align == radio3d::Align::Left    ? "left"
                      : e.align == radio3d::Align::Right ? "right"
                                                         : "center"},
            {"led", e.led == radio3d::LedPlace::Left  ? "left"
                    : e.led == radio3d::LedPlace::Top ? "top"
                    : e.led == radio3d::LedPlace::Bar ? "bar"
                                                      : "none"},
            {"mark", e.mark == radio3d::Mark::Dot ? "dot" : "line"}};
        if (e.hasColor) {
            item["color"] = hex(e.color);
        }
        elements.push_back(std::move(item));
    }
    const radio3d::LcdLayout& lcd = layout_.lcd;
    const radio3d::DialLayout& dial = layout_.dial;
    nlohmann::json marks = nlohmann::json::array();
    for (const double mark : radio3d::kVuMarks) {
        marks.push_back({{"label", (mark > 0 ? "+" : "") + std::to_string(static_cast<int>(mark))},
                         {"angle", radio3d::vuAngle(mark)},
                         {"red", mark > 0}});
    }
    nlohmann::json lines = nlohmann::json::array();
    for (int i = 0; i < radio3d::kCountryLines; ++i) {
        lines.push_back(rect(radio3d::countryLine(i)));
    }
    return nlohmann::json{
        {"facade", layout_.number},
        {"finish", finish_},
        // La texture de la finition sert de fond à la plaque
        {"texture", "assets/textures/metal_brosse_" + finish_ + "_2048.png"},
        {"lcdColor", hex(layout_.lcdColor)},
        {"accent", hex(layout_.accent)},
        {"elements", elements},
        {"lcd", {{"margin", lcd.margin}, {"state", lcd.state}, {"name", lcd.name},
                 {"title", lcd.title}, {"buffer", lcd.buffer}, {"details", lcd.details},
                 {"analyzer", rect(lcd.analyzer)}, {"signal", rect(lcd.signal)},
                 {"columns", lcd.columns}, {"rows", lcd.rows},
                 {"stateDot", lcd.stateDot}, {"nameDot", lcd.nameDot},
                 {"titleDot", lcd.titleDot}, {"detailsDot", lcd.detailsDot}}},
        {"dial", {{"genres", dial.genres}, {"tickTop", dial.tickTop},
                  {"tickBottom", dial.tickBottom}, {"numbers", dial.numbers},
                  {"needleTop", dial.needleTop}, {"needleBottom", dial.needleBottom}}},
        {"vu", {{"sweep", radio3d::kVuSweepDeg}, {"marks", marks}}},
        {"popup", {{"countryPanel", rect(radio3d::kCountryPanel)},
                   {"countryTitle", rect(radio3d::kCountryTitle)},
                   {"countryLines", lines},
                   {"decoderPanel", rect(radio3d::kDecoderPanel)},
                   {"decoderText", rect(radio3d::kDecoderText)},
                   {"decoderOk", rect(radio3d::kDecoderOk)}}}}
        .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

void RadioWebModel::push(Gesture gesture) {
    std::lock_guard<std::mutex> lock(mutex_);
    gestures_.push_back(std::move(gesture));
}

void RadioWebModel::pointer(const std::string& phase, float x, float y) {
    push({phase, x, y, 0, "", false, false});
}

void RadioWebModel::wheel(float x, float y, int direction) {
    push({"wheel", x, y, direction, "", false, false});
}

void RadioWebModel::key(const std::string& name, bool ctrl, bool shift) {
    push({"key", 0, 0, 0, name, ctrl, shift});
}

void RadioWebModel::process(const webradio::RadioView& view,
                            webradio::RadioUiController& controller) {
    std::deque<Gesture> gestures;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        gestures.swap(gestures_);
    }
    radio3d::Inputs inputs;
    for (const Gesture& g : gestures) {
        const radio3d::Point at{g.x, g.y};
        if (g.kind == "down") {
            interaction_.pointerDown(at, view, projection_, inputs);
        } else if (g.kind == "move") {
            interaction_.pointerMove(at, view, projection_, inputs);
        } else if (g.kind == "up") {
            interaction_.pointerUp(at, view, projection_, inputs);
        } else if (g.kind == "cancel") {
            interaction_.pointerCancel(inputs);
        } else if (g.kind == "wheel") {
            interaction_.wheel(at, g.direction, view, projection_, inputs);
        } else if (g.kind == "key") {
            inputs.push_back({RadioInput::Type::Key, g.key, 0, g.ctrl, g.shift});
        }
    }
    for (const RadioInput& input : inputs) {
        controller.enqueueInput(input);
    }
}

nlohmann::json RadioWebModel::state(const webradio::RadioView& view) const {
    nlohmann::json out = view.toJson();
    const radio3d::LcdContent content = radio3d::lcdContent(view, layout_);
    nlohmann::json genres = nlohmann::json::array();
    for (const webradio::PresetView& preset : view.presets) {
        if (genres.size() < 8) {       // la page web montre 8 mémoires
            genres.push_back(radio3d::presetLegend(preset.genre));
        }
    }
    nlohmann::json countryLines = nlohmann::json::array();
    if (view.countries.visible) {
        for (const webradio::CountryItem& item : view.countries.items) {
            countryLines.push_back(radio3d::lcdText(
                item.code + "  " + item.name +
                (item.preferred ? " " + cdpack::text("tuner.fenetre.pays.prefere") : std::string())));
        }
    }
    out["lcd"] = {{"message", content.message},     {"left", content.stateLeft},
                  {"right", content.stateRight},    {"center", content.stateCenter},
                  {"name", content.name},           {"title", content.title},
                  {"details", content.details}};
    out["network"] = radio3d::networkLegend(view, view.power ? view.networkBars : 0);
    out["presetLegends"] = genres;
    out["countryLines"] = countryLines;
    out["firstCountry"] = radio3d::firstCountry(static_cast<int>(view.countries.items.size()),
                                                view.countries.selected);
    // Angles calculés ici : la 2D montre les mêmes valeurs que la 3D
    out["vuAngles"] = {radio3d::vuAngle(view.vuLeftDb), radio3d::vuAngle(view.vuRightDb)};
    out["knobs"] = {{"volume", -135.0 + 2.7 * view.volume},
                    {"station", view.stationAngle + (interaction_.heldKnob() == "station"
                                                         ? interaction_.knobOffsetDeg() * 0.7
                                                         : 0.0)}};
    return out;
}

} // namespace radio2d
