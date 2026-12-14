#include "usb_web_model.h"

#include "usb/messages/messages.h"
#include "usb/surface/usb_carousel.h"
#include "usb/surface/usb_style.h"
#include "usb/ui/blank_cd.h"

#include <cstdio>

namespace usb2d {

using usbsurf::Kind;

namespace {

const char* kindName(Kind kind) {
    switch (kind) {
        case Kind::Plate: return "plate";
        case Kind::Screw: return "screw";
        case Kind::KeyName: return "keyname";
        case Kind::Port: return "port";
        case Kind::Led: return "led";
        case Kind::Engraving: return "engraving";
        case Kind::ModeKey: return "modekey";
        case Kind::Key: return "key";
        case Kind::Cover: return "cover";
        case Kind::Lcd: return "lcd";
        case Kind::Queue: return "queue";
        case Kind::VolumeValue: return "volumevalue";
    }
    return "";
}

std::string hex(const usbsurf::Rgb& c) {
    const auto byte = [](float v) { return static_cast<int>(v * 255.0f + 0.5f); };
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", byte(c.r), byte(c.g), byte(c.b));
    return text;
}

nlohmann::json rect(const usbsurf::Rect& r) { return {r.x, r.y, r.w, r.h}; }

} // namespace

UsbWebModel::UsbWebModel(usbsurf::FacadeLayout layout, std::string finish)
    : layout_(std::move(layout)), finish_(std::move(finish)), interaction_(layout_) {}

std::string UsbWebModel::layoutJson() const {
    nlohmann::json elements = nlohmann::json::array();
    for (const usbsurf::Element& e : layout_.elements) {
        elements.push_back({{"id", e.id},         {"kind", kindName(e.kind)}, {"rect", rect(e.rect)},
                            {"radius", e.radius}, {"command", e.command},     {"icon", e.icon},
                            {"text", e.text},     {"role", e.role},           {"size", e.size},
                            {"spacing", e.spacing}});
    }
    const usbsurf::LcdLayout& lcd = layout_.lcd;
    const usbsurf::SliderLayout& slider = layout_.slider;
    const auto line = [](const usbsurf::LcdLine& l) {
        return nlohmann::json{{"y", l.y}, {"dot", l.dot}};
    };
    const usbsurf::CarouselGeometry c = usbsurf::carouselGeometry(layout_);
    const usbsurf::UsbCarouselStyle& style = usbsurf::usbStyle().carousel;
    const auto colour = [](const uint8_t (&rgb)[3]) {
        char text[8];
        std::snprintf(text, sizeof(text), "#%02X%02X%02X", rgb[0], rgb[1], rgb[2]);
        return std::string(text);
    };
    const nlohmann::json carousel{
        {"panel", rect(c.panel)},          {"center", {c.center.x, c.center.y}},
        {"side", c.side},                  {"previous", rect(c.previous)},
        {"next", rect(c.next)},            {"floorY", c.floorY},
        {"sideByHeight", style.sideByHeight}, {"sideByWidth", style.sideByWidth},
        {"centerY", style.centerY},        {"buttonMin", style.buttonMin},
        {"buttonShare", style.buttonShare}, {"buttonMargin", style.buttonMargin},
        {"sideAngle", style.sideAngle},    {"firstGap", style.firstGap},
        {"nextGap", style.nextGap},        {"shrink", style.shrink},
        {"darken", style.darken},          {"visible", usbsurf::kCarouselSide},
        {"slideMs", style.slideMs},        {"reflection", style.reflection},
        {"cameraDistance", style.cameraDistance},
        {"backTop", colour(style.backTop)}, {"backBottom", colour(style.backBottom)},
        {"button", colour(style.button)},  {"buttonOpacity", style.buttonOpacity},
        {"arrow", colour(style.arrow)},    {"arrowOff", colour(style.arrowOff)},
        {"caption", colour(style.caption)}, {"place", colour(style.place)},
        {"play", colour(style.play)},      {"playBack", colour(style.playBack)},
        {"playBackOpacity", style.playBackOpacity},
        {"artistY", cdpusb::kBlankCdArtistY}, {"albumY", cdpusb::kBlankCdAlbumY},
        {"textWidth", cdpusb::kBlankCdTextWidth}, {"ink", colour(cdpusb::kBlankCdInk)},
        {"screen", static_cast<int>(cdpusb::Screen::Carousel)}};
    return nlohmann::json{
        {"finish", finish_},
        {"carousel", carousel},
        // La texture de la finition sert de fond à la plaque
        {"texture", "assets/textures/metal_brosse_" + finish_ + "_2048.png"},
        {"lcdColor", hex(layout_.lcdColor)},
        {"accent", hex(layout_.accent)},
        {"errorColor", hex(layout_.error)},
        {"elements", elements},
        {"lcd", {{"margin", lcd.margin}, {"state", line(lcd.state)}, {"text", line(lcd.text)},
                 {"bottom", line(lcd.bottom)}, {"bottomZone", rect(lcd.bottomZone)},
                 {"columns", lcd.columns}, {"rows", lcd.rows}}},
        {"slider", {{"present", slider.present()}, {"zone", rect(slider.zone)},
                    {"groove", rect(slider.groove)}, {"knob", {slider.knobWidth, slider.knobHeight}},
                    {"mute", rect(slider.mute)}}}}
        .dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

void UsbWebModel::push(Gesture gesture) {
    std::lock_guard<std::mutex> lock(mutex_);
    gestures_.push_back(std::move(gesture));
}

void UsbWebModel::pointer(const std::string& phase, float x, float y) {
    push({phase, x, y, 0});
}

void UsbWebModel::wheel(float x, float y, int direction) {
    push({"wheel", x, y, direction});
}

void UsbWebModel::setArea(float x, float y, float w, float h) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (w > 0 && h > 0) {
        area_ = {x, y, w, h};
        areaChanged_ = true;
    }
}

void UsbWebModel::process(const cdpusb::UsbView& view,
                          const std::function<void(const cdpusb::UsbInput&)>& send) {
    std::deque<Gesture> gestures;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        gestures.swap(gestures_);
        if (areaChanged_) {
            interaction_.setCarouselArea(area_);
            areaChanged_ = false;
        }
    }
    usbsurf::Inputs inputs;
    for (const Gesture& g : gestures) {
        const usbsurf::Point at{g.x, g.y};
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
        }
    }
    sliderHeld_ = interaction_.sliderHeld();
    for (const cdpusb::UsbInput& input : inputs) {
        send(input);
    }
}

nlohmann::json UsbWebModel::state(const cdpusb::UsbView& view) const {
    nlohmann::json out = view.toJson();
    const usbsurf::LcdFrame frame = usbsurf::lcdFrame(view);
    nlohmann::json list = nlohmann::json::array();
    for (const std::string& entry : frame.list) {
        list.push_back(usbsurf::lcdText(entry));
    }
    out["lcd"] = {{"lit", frame.lit},
                  {"stateLeft", usbsurf::lcdText(frame.stateLeft)},
                  {"stateRight", usbsurf::lcdText(frame.stateRight)},
                  {"blinkState", frame.blinkState},
                  {"text", usbsurf::lcdText(frame.text)},
                  {"scrolls", frame.scrolls},
                  {"framed", frame.framed},
                  {"bottom", static_cast<int>(frame.bottom)},
                  {"fraction", frame.fraction},
                  {"bottomLeft", usbsurf::lcdText(frame.bottomLeft)},
                  {"bottomRight", usbsurf::lcdText(frame.bottomRight)},
                  {"error", frame.error},
                  {"list", list}};
    out["keyLabel"] = !view.power ? std::string()
                      : view.hasKey ? cdpusb::message("plaque.cle", {{"nom", usbsurf::lcdText(view.keyName)}})
                                    : cdpusb::message("plaque.aucune_cle");
    out["sliderHeld"] = sliderHeld_;
    return out;
}

} // namespace usb2d
