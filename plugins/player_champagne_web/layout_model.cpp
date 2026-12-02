#include "layout_model.h"

#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace cdpui {

namespace {

char commandChar(const json& node, const char* key, char fallback) {
    const auto it = node.find(key);
    if (it == node.end() || !it->is_string()) {
        return fallback;
    }
    const std::string value = it->get<std::string>();
    return value.empty() ? fallback : value[0];
}

// Commandes par défaut quand ressources.json ne les précise pas
void applyDefaultCommand(ButtonSpec& button) {
    if (button.name == "play") {
        button.keyEvent = 'p';
        button.momentary = false;
    } else if (button.name == "power") {
        button.keyEvent = '\0';
        button.momentary = false;
    } else if (button.keyEvent == '\0') {
        const char fallback = button.name == "previous" ? 'b'
                              : button.name == "next"   ? 'n'
                              : button.name == "stop"   ? 's'
                              : button.name == "eject"  ? 'e'
                                                        : '\0';
        if (fallback != '\0') {
            button.keyEvent = fallback;
            button.momentary = true;
        } else if (button.name == "bluetooth") {
            button.keyEvent = 'T';
        }
    }
}

const json& arrayOrEmpty(const json& root, const char* key) {
    static const json empty = json::array();
    const auto it = root.find(key);
    return (it != root.end() && it->is_array()) ? *it : empty;
}

} // namespace

const ButtonSpec* LayoutModel::button(const std::string& name) const {
    for (const ButtonSpec& spec : buttons) {
        if (spec.name == name) {
            return &spec;
        }
    }
    return nullptr;
}

bool LayoutModel::parse(const std::string& jsonText, LayoutModel& out) {
    const json root = json::parse(jsonText, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        return false;
    }

    LayoutModel model;
    try {
        for (const json& node : arrayOrEmpty(root, "buttons")) {
            ButtonSpec button;
            button.name = node.value("name", std::string());
            button.keyEvent = commandChar(node, "key_event", '\0');
            button.momentary = node.value("momentary", false);
            button.disabled = node.value("disabled", false);
            if (button.name == "bluetooth") {
                model.bluetooth.scanInput =
                    commandChar(node, "long_press_command", model.bluetooth.scanInput);
            }
            if (button.name == "mute") {
                model.slider.muteX = node.at("top_left").at(0).get<float>();
                model.slider.muteY = node.at("top_left").at(1).get<float>();
                model.slider.muteW = node.value("display_width", model.slider.muteW);
                model.slider.muteH = node.value("display_height", model.slider.muteH);
            }
            applyDefaultCommand(button);
            model.widgetNames.push_back(button.name);
            model.buttons.push_back(button);
        }

        for (const char* section : {"displays", "reflet", "images"}) {
            for (const json& node : arrayOrEmpty(root, section)) {
                const std::string name = node.value("name", std::string());
                if (!node.value("disabled", false)) {
                    model.widgetNames.push_back(name);
                }
                if (name == "volume_slider") {
                    SliderGeometry& s = model.slider;
                    s.present = true;
                    const auto at = [&node](const char* key, float& x, float& y) {
                        if (node.contains(key)) {
                            x = node.at(key).at(0).get<float>();
                            y = node.at(key).at(1).get<float>();
                        }
                    };
                    at("top_left", s.zoneX, s.zoneY);
                    s.zoneW = node.value("display_width", s.zoneW);
                    s.zoneH = node.value("display_height", s.zoneH);
                    at("groove_top_left", s.grooveX, s.grooveY);
                    s.grooveW = node.value("groove_width", s.grooveW);
                    s.grooveH = node.value("groove_height", s.grooveH);
                    s.knobW = node.value("knob_width", s.knobW);
                    s.knobH = node.value("knob_height", s.knobH);
                }
                if (name == "lcd_bottom") {
                    model.equalizerColumns = node.value("columns", model.equalizerColumns);
                    model.equalizerRows = node.value("rectangles", model.equalizerRows);
                    model.equalizerStereo = node.value("stereo", model.equalizerStereo);
                }
            }
        }

        for (const json& node : arrayOrEmpty(root, "popups")) {
            if (node.value("name", std::string()) != "bluetooth_popup") {
                continue;
            }
            BluetoothCommands& commands = model.bluetooth;
            commands.scanOutput = commandChar(node, "scan_output_command", commands.scanOutput);
            commands.cancelSelection = commandChar(node, "cancel_command", commands.cancelSelection);
            commands.maxSelectable = node.value("select_max", commands.maxSelectable);
            if (commands.maxSelectable <= 0 || commands.maxSelectable > 26) {
                commands.maxSelectable = 26;
            }
            int lines = 0;
            while (node.contains("msg" + std::to_string(lines + 1) + "_top_left")) {
                ++lines;
            }
            if (lines > 0) {
                model.popupLines = lines;
            }
        }
    } catch (const json::exception&) {
        return false;
    }

    out = std::move(model);
    return true;
}

} // namespace cdpui
