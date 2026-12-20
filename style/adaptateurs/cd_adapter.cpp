#include "cd_adapter.h"

#include "adapter_common.h"

#include <algorithm>

namespace cdpstyle {
namespace {

using cdpui::UiInput;
using nlohmann::json;

constexpr ButtonName kButtons[] = {
    {"precedent", "previous"}, {"lecture", "play"},        {"suivant", "next"},
    {"arret", "stop"},         {"ejecter", "eject"},       {"marche", "power"},
    {"bluetooth", "bluetooth"},{"egaliseur", "eq"},        {"muet", "mute"},
    {"source.cd", "cd"},       {"source.radio", "tuner"},  {"source.usb", "usb"},
};

int durationOf(const cdpui::CdDisc& disc, int track) {
    return track >= 1 && static_cast<size_t>(track) <= disc.durations.size() ? disc.durations[track - 1] : -1;
}

std::string titleOf(const cdpui::CdDisc& disc, int track) {
    return track >= 1 && static_cast<size_t>(track) <= disc.titles.size() ? disc.titles[track - 1] : std::string();
}

Window cdWindow(const json& popups) {
    Window window;
    const json& bt = popups.at("bt");
    const json& pin = popups.at("pin");
    const json& ir = popups.at("ir");
    if (bt.at("visible").get<bool>()) {
        window.kind = WindowKind::List;
        window.title = "BLUETOOTH";
        window.loading = bt.at("mode").get<std::string>() == "loading";
        for (const json& item : bt.at("items")) {
            window.items.push_back({"", item.at("label").get<std::string>(), "",
                                    item.at("connected").get<bool>(), true});
        }
        window.selected = bt.at("selected").get<int>();
    } else if (pin.at("visible").get<bool>()) {
        window.kind = WindowKind::Keypad;
        window.input = pin.at("digits").get<std::string>();
    } else if (ir.at("visible").get<bool>()) {
        window.kind = WindowKind::Message;
        window.confirm = ir.at("decision").get<bool>();
        for (const char* key : {"progress", "question", "command", "status"}) {
            const std::string line = ir.value(key, std::string());
            if (!line.empty()) {
                window.lines.push_back(line);
            }
        }
    }
    return window;
}

} // namespace

ScreenState cdState(const json& view, const cdpui::CdDisc& disc, const CdExtras& extras) {
    ScreenState s;
    const bool power = view.at("power").get<bool>();
    s.set("source", "cd");
    s.set("marche", power);

    for (const ButtonName& name : kButtons) {
        const auto button = view.at("buttons").find(name.button);
        if (button != view.at("buttons").end()) {
            s.commands[name.command] = {button->at("enabled").get<bool>(), button->at("on").get<bool>(),
                                        button->at("blinking").get<bool>()};
        }
    }
    const json& volume = view.at("volume");
    const bool volumeEnabled = volume.at("enabled").get<bool>();
    s.commands["volume"] = s.commands["volume.pas"] = {volumeEnabled, false, false};
    s.set("volume", volume.at("value").get<int>());
    s.set("muet", volume.at("muted").get<bool>());
    s.set("bluetooth", s.command("bluetooth").active);
    s.window = cdWindow(view.at("popups"));

    const json& lcd = view.at("lcd");
    if (lcd.at("message").get<bool>()) {
        s.set("message", lcd.at("bottom").get<std::string>());
    }
    if (!power) {
        return s;
    }
    // Modes tenus par l'hôte : l'ancienne interface du CD n'a pas ces touches
    s.commands["aleatoire"] = {true, extras.shuffle, false};
    s.commands["repetition"] = {true, extras.repeat, false};
    s.set("aleatoire", extras.shuffle ? 1 : 0);
    s.set("repetition", extras.repeat ? 1 : 0);
    s.set("etat", disc.playing ? "lecture" : disc.paused ? "pause" : "arret");
    if (disc.trackCount == 0) {
        // Pas de disque lisible : l'écran reprend ce que dit l'afficheur
        if (!s.has("message")) {
            const std::string top = lcd.at("top").get<std::string>();
            const std::string bottom = lcd.at("bottom").get<std::string>();
            s.set("message", top.empty() || bottom.empty() ? top + bottom : top + " " + bottom);
        }
        return s;
    }

    s.set("principal", disc.artist);
    s.set("album", disc.album);
    s.set("titre", titleOf(disc, disc.currentTrack));
    s.set("numero", disc.currentTrack);
    s.set("total", disc.trackCount);
    s.set("format", "CD-DA 16/44,1");
    const int duration = durationOf(disc, disc.currentTrack);
    if (duration >= 0) {
        s.set("temps", formatClock(disc.seconds));
        s.set("duree", formatClock(duration));
        s.set("reste", "-" + formatClock(std::max(0, duration - disc.seconds)));
        if (duration > 0) {
            s.set("progression", std::clamp(static_cast<double>(disc.seconds) / duration, 0.0, 1.0));
        }
    }
    if (disc.currentTrack < disc.trackCount) {
        s.set("suivant", titleOf(disc, disc.currentTrack + 1));
    }
    int total = 0;
    for (int length : disc.durations) {
        total += length;
    }
    if (total > 0) {
        s.set("duree_totale", formatClock(total));
    }
    for (int track = 1; track <= disc.trackCount; ++track) {
        const int length = durationOf(disc, track);
        s.list.push_back({twoDigits(track), titleOf(disc, track), length < 0 ? "" : formatClock(length),
                          track == disc.currentTrack, true});
    }
    s.spectrum = extras.spectrum;
    s.cover = extras.cover;
    return s;
}

std::vector<UiInput> cdInputs(const Command& command, const ScreenState& state) {
    if (const char* button = buttonFor(kButtons, command.name)) {
        return touch<UiInput>(button, command.phase);
    }
    auto one = [](UiInput::Type type, const std::string& text = {}, int index = 0) {
        return std::vector<UiInput>{makeInput<UiInput>(type, text, index)};
    };
    const Window& window = state.window;
    if (command.name == "volume") {
        return one(UiInput::Type::Volume, {}, command.value);
    }
    if (command.name == "configuration.bluetooth") {
        return {makeInput<UiInput>(UiInput::Type::ChooseBluetooth)};
    }
    if (command.name == "configuration.appairer") {
        return {makeInput<UiInput>(UiInput::Type::PairRemote)};
    }
    if (command.name == "configuration.infrarouge") {
        return {makeInput<UiInput>(UiInput::Type::LearnIr)};
    }
    if (command.name == "volume.pas") {
        return one(UiInput::Type::VolumeStep, {}, command.value);
    }
    if (window.kind == WindowKind::List) {
        if (command.name == "fenetre.choisir") {
            return one(UiInput::Type::BtSelect, {}, command.value);
        }
        if (command.name == "fenetre.defiler") {
            return one(UiInput::Type::BtScroll, {}, command.value);
        }
        // « Annuler » est la dernière ligne de la liste
        if (command.name == "fenetre.fermer" && !window.items.empty()) {
            return one(UiInput::Type::BtSelect, {}, static_cast<int>(window.items.size()) - 1);
        }
    }
    if (window.kind == WindowKind::Keypad) {
        if (command.name == "fenetre.saisie") {
            return one(UiInput::Type::PinKey, command.text);
        }
        if (command.name == "fenetre.effacer") {
            return one(UiInput::Type::PinKey, "EFF");
        }
        if (command.name == "fenetre.valider") {
            return one(UiInput::Type::PinKey, "OK");
        }
    }
    if (window.kind == WindowKind::Message) {
        if (command.name == "fenetre.valider") {
            return one(UiInput::Type::IrValidate);
        }
        if (command.name == "fenetre.fermer") {
            return one(UiInput::Type::IrCancel);
        }
    }
    return {};
}

} // namespace cdpstyle
