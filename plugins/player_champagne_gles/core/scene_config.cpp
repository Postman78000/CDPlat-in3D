#include "scene_config.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <stdexcept>

using json = nlohmann::json;

namespace cdp3d {

const ButtonLayout* SceneLayout::button(const std::string& name) const {
    for (const ButtonLayout& item : buttons) {
        if (item.name == name) {
            return &item;
        }
    }
    return nullptr;
}

ButtonStyle Scene3dConfig::style(const std::string& name) const {
    const auto it = buttons.find(name);
    if (it != buttons.end()) {
        return it->second;
    }
    // Teinte des icônes allumées de l'interface 2D
    return {name, Rgb::bytes(30, 185, 255), Rgb::bytes(62, 50, 32)};
}

namespace {

Point readPoint(const json& node, const char* key, Point fallback) {
    const auto it = node.find(key);
    if (it == node.end()) {
        return fallback;
    }
    return {it->at(0).get<float>(), it->at(1).get<float>()};
}

Rect readRect(const json& node, const char* atKey, const char* widthKey, const char* heightKey,
              Rect fallback) {
    const Point at = readPoint(node, atKey, {fallback.x, fallback.y});
    return {at.x, at.y, node.value(widthKey, fallback.w), node.value(heightKey, fallback.h)};
}

Rect widgetRect(const json& node, Rect fallback) {
    return readRect(node, "top_left", "display_width", "display_height", fallback);
}

Rgb readColor(const json& node, const char* key, Rgb fallback) {
    const auto it = node.find(key);
    if (it == node.end()) {
        return fallback;
    }
    return Rgb::bytes(it->at(0).get<int>(), it->at(1).get<int>(), it->at(2).get<int>());
}

float readNumber(const json& node, const char* key, float fallback, float low, float high) {
    return std::clamp(node.value(key, fallback), low, high);
}

const json& section(const json& root, const char* key) {
    static const json empty = json::object();
    const auto it = root.find(key);
    if (it == root.end()) {
        return empty;
    }
    if (!it->is_object()) {
        throw std::runtime_error(std::string(key) + " : objet attendu");
    }
    return *it;
}

const json& list(const json& root, const char* key) {
    static const json empty = json::array();
    const auto it = root.find(key);
    return (it != root.end() && it->is_array()) ? *it : empty;
}

void readLayout(const json& root, SceneLayout& layout) {
    for (const json& node : list(root, "buttons")) {
        if (node.value("disabled", false)) {
            continue;
        }
        ButtonLayout button;
        button.name = node.value("name", std::string());
        button.rect = widgetRect(node, {0, 0, 129, 80});
        button.layer = node.value("layer", 1);
        const std::string block = node.value("bloc", std::string("commandes"));
        if (block != "commandes" && block != "afficheurs") {
            throw std::runtime_error("bloc : 'commandes' ou 'afficheurs' attendu");
        }
        button.block = block == "afficheurs" ? Block::Displays : Block::Controls;
        layout.buttons.push_back(button);
    }
    for (const json& node : list(root, "images")) {
        if (node.value("name", std::string()) == "lcd_fond") {
            layout.lcdFrame = widgetRect(node, layout.lcdFrame);
        }
    }
    for (const json& node : list(root, "displays")) {
        const std::string name = node.value("name", std::string());
        if (name == "lcd_top") {
            layout.lcdTop = widgetRect(node, layout.lcdTop);
            layout.msg1 = readPoint(node, "msg1_top_left", {layout.lcdTop.x, layout.lcdTop.y});
            layout.msg2 = readPoint(node, "msg2_top_left",
                                    {layout.lcdTop.x, layout.lcdTop.y + layout.lcdTop.h / 2});
        } else if (name == "lcd_bottom") {
            layout.lcdBottom = widgetRect(node, layout.lcdBottom);
            layout.equalizer = readRect(node, "eq_top_left", "eq_display_width",
                                        "eq_display_height", layout.equalizer);
            // Mêmes valeurs que LayoutModel, qui configure le spectre du moteur
            layout.equalizerColumns = node.value("columns", layout.equalizerColumns);
            layout.equalizerRows = node.value("rectangles", layout.equalizerRows);
            layout.equalizerStereo = node.value("stereo", layout.equalizerStereo);
        } else if (name == "cover_art") {
            layout.coverFrame = widgetRect(node, layout.coverFrame);
        } else if (name == "volume_slider") {
            layout.slider.present = true;
            layout.slider.zone = widgetRect(node, layout.slider.zone);
            layout.slider.groove = readRect(node, "groove_top_left", "groove_width",
                                            "groove_height", layout.slider.groove);
            layout.slider.knobWidth = node.value("knob_width", layout.slider.knobWidth);
            layout.slider.knobHeight = node.value("knob_height", layout.slider.knobHeight);
        }
    }
    for (const json& node : list(root, "popups")) {
        const std::string name = node.value("name", std::string());
        if (name == "bluetooth_popup") {
            layout.btPopup = widgetRect(node, layout.btPopup);
            layout.btZoom = node.value("msg_zoom", 1.0f);
            for (int i = 1;; ++i) {
                const std::string key = "msg" + std::to_string(i) + "_top_left";
                if (!node.contains(key)) {
                    break;
                }
                layout.btLines.push_back(readPoint(node, key.c_str(), {}));
            }
        } else if (name == "ir_learning_popup") {
            layout.irPopup = widgetRect(node, layout.irPopup);
        }
    }
    // Fenêtre d'apprentissage infrarouge d'une scène compacte : scene3d.ir_popup = [x, y, l, h]
    const auto scene = root.find("scene3d");
    if (scene != root.end() && scene->is_object() && scene->contains("ir_popup")) {
        const json& r = scene->at("ir_popup");
        layout.irPopup = {r.at(0).get<float>(), r.at(1).get<float>(), r.at(2).get<float>(),
                          r.at(3).get<float>()};
    }
    if (layout.btLines.empty()) {
        const float step = (layout.btPopup.h - 20) / 5;
        for (int i = 0; i < 5; ++i) {
            layout.btLines.push_back(
                {layout.btPopup.x + 10, layout.btPopup.y + 10 + static_cast<float>(i) * step});
        }
    }
    layout.equalizerColumns = std::clamp(layout.equalizerColumns, 1, 32);
    layout.equalizerRows = std::clamp(layout.equalizerRows, 1, 32);
}

void readMaterial(const json& node, MaterialConfig& material) {
    material.color = readColor(node, "color", material.color);
    if (node.contains("brush")) {
        const std::string brush = node.at("brush").get<std::string>();
        if (brush != "horizontal" && brush != "concentric") {
            throw std::runtime_error("brush : 'horizontal' ou 'concentric' attendu");
        }
        material.concentric = brush == "concentric";
    }
    material.brushStrength = readNumber(node, "brush_strength", material.brushStrength, 0, 1);
    material.roughness = readNumber(node, "roughness", material.roughness, 0.05f, 1);
}

void readSpan(const json& node, const char* key, BlockSpan& span) {
    const auto it = node.find(key);
    if (it == node.end()) {
        return;
    }
    span.x = it->at(0).get<float>();
    span.width = it->at(1).get<float>();
    if (span.x < 0 || span.width <= 0) {
        throw std::runtime_error(std::string("format.") + key + " : [x, largeur] positifs attendus");
    }
}

void readScene3d(const json& scene, Scene3dConfig& config) {
    const json& format = section(scene, "format");
    config.format.width = readNumber(format, "width", config.format.width, 256, kMaxSceneWidth);
    config.format.height = readNumber(format, "height", config.format.height, 100, kMaxStackHeight);
    readSpan(format, "commandes", config.controlsSpan);
    readSpan(format, "afficheurs", config.displaysSpan);
    config.sequence.format = config.format;
    const json& camera = section(scene, "camera");
    CameraConfig& cam = config.camera;
    cam.fovDeg = readNumber(camera, "fov_deg", cam.fovDeg, 5, 60);
    cam.pitchDeg = readNumber(camera, "pitch_deg", cam.pitchDeg, -15, 15);
    cam.parallax = camera.value("parallax", cam.parallax);
    cam.parallaxYawDeg = readNumber(camera, "parallax_yaw_deg", cam.parallaxYawDeg, 0, 10);
    cam.parallaxPitchDeg = readNumber(camera, "parallax_pitch_deg", cam.parallaxPitchDeg, 0, 10);
    cam.idlePeriodS = readNumber(camera, "idle_period_s", cam.idlePeriodS, 2, 600);

    config.quality = scene.value("quality", config.quality);

    const json& materials = section(scene, "materials");
    readMaterial(section(materials, "facade"), config.facade);
    readMaterial(section(materials, "button"), config.button);
    config.finishTile =
        readNumber(materials, "finish_tile", config.finishTile, 256, 4096);
    config.lcdBackground =
        readColor(section(materials, "lcd"), "background", config.lcdBackground);

    const json& facade = section(scene, "facade");
    FacadeConfig& shape = config.facadeShape;
    shape.thickness = readNumber(facade, "thickness", shape.thickness, 4, 60);
    shape.cornerRadius = readNumber(facade, "corner_radius", shape.cornerRadius, 0, 60);
    shape.bevel = readNumber(facade, "bevel", shape.bevel, 0, 10);
    shape.screws = facade.value("screws", shape.screws);
    if (facade.contains("drawer")) {
        const json& d = facade.at("drawer");
        shape.drawer = {d.at(0).get<float>(), d.at(1).get<float>(), d.at(2).get<float>(),
                        d.at(3).get<float>()};
    }

    const json& trayNode = section(scene, "tray");
    CdTrayConfig& tray = config.tray;
    tray.enabled = trayNode.value("enabled", tray.enabled);
    const auto trayNumber = [&trayNode](const char* key, float& value, float low, float high) {
        value = readNumber(trayNode, key, value, low, high);
    };
    trayNumber("plate_width_ratio", tray.plateWidthRatio, 0.5f, 0.99f);
    trayNumber("rim_mm", tray.rimMm, 0.5f, 20);
    trayNumber("disc_thickness_mm", tray.discThicknessMm, 0.5f, 3);
    trayNumber("hole_mm", tray.holeMm, 1, 40);
    trayNumber("plate_top", tray.plateTop, -60, 60);
    trayNumber("plate_thickness", tray.plateThickness, 6, 80);
    trayNumber("well_depth", tray.wellDepth, 1, 40);
    trayNumber("small_well_depth", tray.smallWellDepth, 0, 40);
    tray.smallWell = trayNode.value("small_well", tray.smallWell);
    tray.segments = std::clamp(trayNode.value("segments", tray.segments), 12, 256);
    trayNumber("face_thickness", tray.faceThickness, 2, 30);
    trayNumber("face_bevel", tray.faceBevel, 0, 6);
    trayNumber("face_gap", tray.faceGap, 0, 20);
    trayNumber("travel", tray.travel, 0, 1200);

    const json& sequenceNode = section(scene, "sequence");
    SequenceConfig& sequence = config.sequence;
    const auto sequenceNumber = [&sequenceNode](const char* key, float& value, float low,
                                                float high) {
        value = readNumber(sequenceNode, key, value, low, high);
    };
    sequenceNumber("recoil_ms", sequence.recoilMs, 0, 10000);
    sequenceNumber("open_ms", sequence.openMs, 0, 10000);
    sequenceNumber("disc_ms", sequence.discMs, 0, 10000);
    sequenceNumber("close_ms", sequence.closeMs, 0, 10000);
    sequenceNumber("return_ms", sequence.returnMs, 0, 10000);
    sequenceNumber("cover_wait_ms", sequence.coverWaitMs, 0, 20000);
    sequenceNumber("yaw_deg", sequence.yawDeg, -80, 80);
    sequenceNumber("pitch_deg", sequence.pitchDeg, -80, 80);
    sequenceNumber("depth_ratio", sequence.depthRatio, 0.1f, 2);
    sequenceNumber("body_roughness", sequence.bodyRoughness, 0.05f, 1);
    sequenceNumber("fit_margin", sequence.fitMargin, 0, 0.5f);
    sequenceNumber("disc_drop_height", sequence.discDropHeight, 0, 3000);
    sequenceNumber("disc_turns", sequence.discTurns, 0, 10);
    sequence.bodyColor = readColor(sequenceNode, "body_color", sequence.bodyColor);

    const json& buttonDefaults = section(scene, "button_defaults");
    ButtonShape& button = config.buttonShape;
    button.height = readNumber(buttonDefaults, "height", button.height, 2, 40);
    button.travel = readNumber(buttonDefaults, "travel", button.travel, 0, button.height);
    button.cornerRadius = readNumber(buttonDefaults, "corner_radius", button.cornerRadius, 0, 40);
    button.bevel = readNumber(buttonDefaults, "bevel", button.bevel, 0, 8);
    button.wellDepth = readNumber(buttonDefaults, "well_depth", button.wellDepth, 0, 20);

    for (const auto& item : section(scene, "buttons").items()) {
        ButtonStyle style = config.style(item.key());
        style.icon = item.value().value("icon", style.icon);
        style.ledOn = readColor(item.value(), "led_on", style.ledOn);
        style.ledOff = readColor(item.value(), "led_off", style.ledOff);
        config.buttons[item.key()] = style;
    }

    const json& animations = section(scene, "animations");
    AnimationConfig& anim = config.animations;
    anim.pressMs = readNumber(animations, "press_ms", anim.pressMs, 0, 2000);
    anim.releaseMs = readNumber(animations, "release_ms", anim.releaseMs, 0, 2000);
    anim.releaseOvershoot =
        readNumber(animations, "release_overshoot", anim.releaseOvershoot, 0, 0.5f);
    anim.popupOpenMs = readNumber(animations, "popup_open_ms", anim.popupOpenMs, 0, 2000);
    anim.popupCloseMs = readNumber(animations, "popup_close_ms", anim.popupCloseMs, 0, 2000);
    anim.powerOnMs = readNumber(animations, "power_on_ms", anim.powerOnMs, 0, 5000);
    anim.coverMs = readNumber(animations, "cover_ms", anim.coverMs, 0, 5000);

    config.equalizerDecayMs = readNumber(section(scene, "equalizer"), "decay_ms",
                                         config.equalizerDecayMs, 0, 5000);
}

} // namespace

void swapBlocks(SceneLayout& layout, Scene3dConfig& config) {
    const BlockSpan& controls = config.controlsSpan;
    const BlockSpan& displays = config.displaysSpan;
    if (controls.width <= 0 || displays.width <= 0) {
        return;
    }
    // Le bloc de gauche prend la place du bloc de droite, aligné sur son bord extérieur, et
    // réciproquement : appliqué deux fois, l'échange redonne la mise en page d'origine
    const bool controlsLeft = controls.x <= displays.x;
    const float newControlsX =
        controlsLeft ? displays.x + displays.width - controls.width : displays.x;
    const float newDisplaysX =
        controlsLeft ? controls.x : controls.x + controls.width - displays.width;
    const float controlsShift = newControlsX - controls.x;
    const float displaysShift = newDisplaysX - displays.x;
    const auto shift = [](Rect& r, float dx) { r.x += dx; };
    const auto shiftPoint = [](Point& p, float dx) { p.x += dx; };

    for (ButtonLayout& button : layout.buttons) {
        shift(button.rect, button.block == Block::Displays ? displaysShift : controlsShift);
    }
    shift(config.facadeShape.drawer, controlsShift);

    shift(layout.slider.zone, displaysShift);
    shift(layout.slider.groove, displaysShift);
    for (Rect* r : {&layout.lcdFrame, &layout.lcdTop, &layout.lcdBottom, &layout.equalizer,
                    &layout.coverFrame, &layout.btPopup, &layout.irPopup}) {
        shift(*r, displaysShift);
    }
    shiftPoint(layout.msg1, displaysShift);
    shiftPoint(layout.msg2, displaysShift);
    for (Point& p : layout.btLines) {
        shiftPoint(p, displaysShift);
    }

    // Les blocs eux-mêmes changent de place : une seconde application les remet comme avant
    config.controlsSpan = BlockSpan{newControlsX, controls.width};
    config.displaysSpan = BlockSpan{newDisplaysX, displays.width};
}

bool parseSceneResources(const std::string& jsonText, SceneLayout& layout, Scene3dConfig& config,
                         std::string& error) {
    const json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        error = "JSON invalide";
        return false;
    }
    SceneLayout newLayout;
    Scene3dConfig newConfig;
    try {
        readLayout(root, newLayout);
        readScene3d(section(root, "scene3d"), newConfig);
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    layout = std::move(newLayout);
    config = std::move(newConfig);
    return true;
}

} // namespace cdp3d
