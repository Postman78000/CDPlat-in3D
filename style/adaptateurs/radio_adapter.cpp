#include "radio_adapter.h"

#include "adapter_common.h"

#include <algorithm>

namespace cdpstyle {
namespace {

using webradio::RadioInput;
using webradio::RadioView;
using webradio::StreamState;

constexpr ButtonName kButtons[] = {
    {"precedent", "previous"},  {"lecture", "play"},       {"suivant", "next"},
    {"arret", "stop"},          {"marche", "power"},       {"bluetooth", "bluetooth"},
    {"egaliseur", "eq"},        {"muet", "mute"},          {"recherche", "search"},
    {"pays", "country"},        {"genre", "genre"},        {"source.cd", "cd"},
    {"source.radio", "radio"},  {"source.usb", "usb"},
};

// « — » veut dire « rien à montrer » : le champ est alors absent
std::string known(const std::string& text) {
    return text == "—" ? std::string() : text;
}

const char* stateName(StreamState state) {
    switch (state) {
        case StreamState::Stopped: return "arret";
        case StreamState::Live: return "lecture";
        case StreamState::Connecting:
        case StreamState::Buffering: return "chargement";
        default: break;
    }
    return "erreur";
}

Window radioWindow(const RadioView& view) {
    Window window;
    if (view.decoder.visible) {
        window.kind = WindowKind::Message;
        window.lines = view.decoder.lines;
    } else if (view.search.visible) {
        window.kind = WindowKind::TextInput;
        window.input = view.search.text;
        window.loading = view.search.loading;
        window.selected = view.search.selected;
        window.confirm = true;
        if (!view.search.stationName.empty()) {
            window.lines.push_back(view.search.stationName);
        }
    } else if (view.countries.visible) {
        window.kind = WindowKind::List;
        window.title = view.countries.title;
        window.loading = view.countries.loading;
        window.selected = view.countries.selected;
        for (const auto& item : view.countries.items) {
            window.items.push_back({"", item.name,
                                    item.stationCount > 0 ? std::to_string(item.stationCount) : "", false, true});
        }
    }
    return window;
}

} // namespace

ScreenState radioState(const RadioView& view) {
    ScreenState s;
    s.set("source", "radio");
    s.set("marche", view.power);
    for (const ButtonName& name : kButtons) {
        const webradio::ButtonView button = view.button(name.button);
        s.commands[name.command] = {button.enabled, button.on, false};
    }
    s.commands["volume"] = s.commands["volume.pas"] = s.commands["station.pas"] = {view.power, false, false};
    s.commands["memoire"] = {view.power, false, false};
    s.commands["muet"].active = view.muted;
    s.commands["bluetooth"].active = view.bluetooth;
    s.set("volume", view.volume);
    s.set("muet", view.muted);
    s.set("bluetooth", view.bluetooth);
    s.set("cadran.position", view.dialPosition);
    s.dial = view.dialNames;

    int number = 1;
    for (const webradio::PresetView& preset : view.presets) {
        s.memories.push_back({std::to_string(number++), preset.name, preset.filled ? known(preset.genre) : "",
                              preset.active, preset.filled});
        if (preset.filled) {
            s.memories.back().picture.encoded = preset.logo;
        }
    }
    if (!view.power) {
        return s;
    }
    s.set("etat", stateName(view.state));
    s.set("etat_texte", view.stateText);
    s.set("direct", view.state == StreamState::Live);
    s.set("surtitre", known(view.position));
    s.set("principal", known(view.station));
    s.set("titre", known(view.title));
    s.set("genre", known(view.genre));
    s.set("format", known(view.format));
    s.set("message", view.message);
    if (view.state == StreamState::Live || view.state == StreamState::Buffering) {
        s.set("tampon", view.bufferPercent);
    }
    s.set("reseau", view.networkBars);
    s.set("qualite", view.quality);
    s.set("memorisee", view.recordLed);
    s.spectrum = view.spectrum;
    if (!view.logo.empty()) {
        s.cover.encoded = std::make_shared<const std::string>(view.logo);
        s.cover.origin = "station";
    }
    s.window = radioWindow(view);
    return s;
}

std::vector<RadioInput> radioInputs(const Command& command, const ScreenState& state) {
    if (const char* button = buttonFor(kButtons, command.name)) {
        // Bouton unique Lecture/Arrêt : un flux en direct s'arrête, sans pause. Dans une fenêtre,
        // la touche garde son rôle de validation.
        const std::string playback = state.text("etat");
        if (command.name == "lecture" && state.window.kind == WindowKind::None &&
            (playback == "lecture" || playback == "chargement")) {
            button = "stop";
        }
        return touch<RadioInput>(button, command.phase);
    }
    auto one = [](RadioInput::Type type, const std::string& text = {}, int index = 0) {
        return std::vector<RadioInput>{makeInput<RadioInput>(type, text, index)};
    };
    if (command.name == "memoire") {
        if (command.value < 1 || command.value > static_cast<int>(state.memories.size())) {
            return {};
        }
        return touch<RadioInput>("preset" + std::to_string(command.value), command.phase);
    }
    if (command.name == "volume") {
        const int delta = std::clamp(command.value, 0, 100) - static_cast<int>(state.number("volume"));
        return delta == 0 ? std::vector<RadioInput>{} : one(RadioInput::Type::VolumeDelta, {}, delta);
    }
    if (command.name == "volume.pas") {
        return one(RadioInput::Type::VolumeDelta, {}, command.value);
    }
    if (command.name == "station.pas") {
        return one(RadioInput::Type::StationSteps, {}, command.value);
    }
    if (state.window.kind == WindowKind::None) {
        return {};
    }
    if (command.name == "fenetre.choisir") {
        return one(RadioInput::Type::ListSelect, {}, command.value);
    }
    if (command.name == "fenetre.defiler") {
        return one(RadioInput::Type::ListScroll, {}, command.value);
    }
    if (command.name == "fenetre.fermer") {
        return one(RadioInput::Type::Key, "Escape");
    }
    if (command.name == "fenetre.valider") {
        return one(RadioInput::Type::Key, "Enter");
    }
    if (command.name == "fenetre.saisie") {
        return one(RadioInput::Type::Key, command.text);
    }
    if (command.name == "fenetre.effacer") {
        return one(RadioInput::Type::Key, "Backspace");
    }
    return {};
}

} // namespace cdpstyle
