#include "usb_adapter.h"

#include "adapter_common.h"
#include "usb/messages/messages.h"

#include <algorithm>

namespace cdpstyle {
namespace {

using cdpusb::Screen;
using cdpusb::UsbInput;
using cdpusb::UsbView;

constexpr ButtonName kButtons[] = {
    {"precedent", "previous"},      {"lecture", "play"},       {"suivant", "next"},
    {"arret", "stop"},              {"marche", "power"},       {"bluetooth", "bluetooth"},
    {"egaliseur", "eq"},            {"muet", "mute"},          {"aleatoire", "shuffle"},
    {"repetition", "repeat"},       {"dossier", "source"},     {"parcourir", "navigate"},
    {"source.cd", "switch:cd"},     {"source.radio", "switch:radio"},
    {"source.usb", "switch:usb"},
};

void addRows(Window& window, const std::vector<std::string>& entries, int selected) {
    window.kind = WindowKind::List;
    window.selected = selected;
    for (size_t i = 0; i < entries.size(); ++i) {
        window.items.push_back({"", entries[i], "", static_cast<int>(i) == selected, true});
    }
}

Window usbWindow(const UsbView& view) {
    Window window;
    switch (view.screen) {
        case Screen::Error:
            window.kind = WindowKind::Message;
            window.title = view.errorTitle;
            window.lines = {view.errorDetail};
            break;
        case Screen::DecoderHelp:
            window.kind = WindowKind::Message;
            window.lines = view.helpLines;
            break;
        case Screen::Rename:
            window.kind = WindowKind::TextInput;
            window.input = view.renameText;
            window.confirm = true;
            break;
        case Screen::Contact:
            window.kind = WindowKind::TextInput;
            window.title = view.contactTitle;
            window.input = view.contactText;
            window.confirm = true;
            window.symbols = true;
            window.lines = {view.contactMessage};
            if (view.contactRefused) {
                window.lines.push_back(view.contactInvalid);
            }
            break;
        case Screen::SourceMenu:
            window.title = view.menuKeyName;
            addRows(window, view.menuEntries, view.menuSelected);
            break;
        case Screen::Bluetooth:
            window.title = "BLUETOOTH";
            window.loading = view.btLoading;
            addRows(window, view.btEntries, view.btSelected);
            break;
        case Screen::SourceSelect: {
            std::vector<std::string> labels;
            for (const auto& source : view.sources) {
                labels.push_back(source.label);
            }
            addRows(window, labels, view.sourceSelected);
            break;
        }
        case Screen::Navigation:
            window.title = view.navLevel;
            addRows(window, view.navEntries, view.navSelected);
            window.input = view.navTyped;
            break;
        case Screen::Carousel:
            window.kind = WindowKind::Covers;
            window.position = view.carousel.position;
            if (view.carousel.count > 0) {
                window.lines = {std::to_string(view.carousel.position + 1) + " / " +
                                std::to_string(view.carousel.count)};
            }
            for (const cdpusb::CarouselItemView& item : view.carousel.items) {
                ListItem entry{"", item.album, item.artist, item.offset == 0, true};
                if (item.art && !item.art->rgba.empty()) {
                    entry.picture.rgba = std::shared_ptr<const std::vector<uint8_t>>(item.art, &item.art->rgba);
                    entry.picture.width = item.art->width;
                    entry.picture.height = item.art->height;
                }
                if (item.offset == 0) {
                    window.selected = static_cast<int>(window.items.size());
                }
                window.items.push_back(std::move(entry));
            }
            break;
        default:
            break;
    }
    return window;
}

} // namespace

ScreenState usbState(const UsbView& view) {
    ScreenState s;
    s.set("source", "usb");
    s.set("marche", view.power);
    for (const ButtonName& name : kButtons) {
        const cdpusb::ButtonView button = view.button(name.button);
        s.commands[name.command] = {button.enabled, button.on, false};
    }
    s.commands["volume"] = s.commands["volume.pas"] = {view.power, false, false};
    s.commands["muet"].active = view.muted;
    s.commands["bluetooth"].active = view.bluetooth;
    s.set("volume", view.volume);
    s.set("muet", view.muted);
    s.set("bluetooth", view.bluetooth);
    if (!view.power) {
        return s;
    }
    const bool playing = view.screen == Screen::Playing;
    s.commands["lecture"].blinking = playing && view.paused;
    s.set("etat", view.screen == Screen::Error ? "erreur"
                  : view.scanning              ? "chargement"
                  : !playing                   ? "arret"
                  : view.paused                ? "pause"
                                               : "lecture");
    s.set("aleatoire", view.shuffle);
    s.set("repetition", view.repeat);
    s.set("liste.info", view.keyName);
    switch (view.screen) {
        case Screen::NoKey:
            s.set("message", cdpusb::message("afficheur.sans_cle"));
            break;
        case Screen::Scanning:
            s.set("message", cdpusb::message("afficheur.scan.titre"));
            break;
        case Screen::Resume:
            s.set("message", cdpusb::message("afficheur.reprise.titre") + " " + view.resumeTitle);
            break;
        default:
            break;
    }
    s.set("principal", view.artist.empty() ? view.scopeArtist : view.artist);
    s.set("titre", view.title);
    s.set("album", view.album);
    s.set("format", view.format);
    s.set("replaygain", view.replayGain);
    if (view.total > 0) {
        s.set("numero", view.number);
        s.set("total", view.total);
    }
    if (playing) {
        s.set("temps", formatClock(view.position));
        if (view.duration > 0) {
            s.set("duree", formatClock(view.duration));
            s.set("reste", "-" + formatClock(std::max(0.0, view.duration - view.position)));
            s.set("progression", std::clamp(view.position / view.duration, 0.0, 1.0));
        }
    }
    for (const cdpusb::UpcomingView& track : view.upcoming) {
        if (track.current) {
            s.list.clear();     // « à suivre » : de la piste en cours à la fin
        }
        s.list.push_back({twoDigits(track.number), track.title,
                          track.duration > 0 ? formatClock(track.duration) : "", track.current, true});
    }
    if (s.list.size() > 1 && s.list.front().current) {
        s.set("suivant", s.list[1].text);
    }
    s.spectrum = view.spectrum;
    if (view.cover && !view.cover->rgba.empty()) {
        // Les pixels restent ceux de la vue, sans copie
        s.cover.rgba = std::shared_ptr<const std::vector<uint8_t>>(view.cover, &view.cover->rgba);
        s.cover.width = view.cover->width;
        s.cover.height = view.cover->height;
        s.cover.origin = "dossier";
    }
    s.window = usbWindow(view);
    return s;
}

std::vector<UsbInput> usbInputs(const Command& command, const ScreenState& state) {
    if (const char* button = buttonFor(kButtons, command.name)) {
        return touch<UsbInput>(button, command.phase);
    }
    auto one = [](UsbInput::Type type, const std::string& text = {}, int index = 0) {
        return std::vector<UsbInput>{makeInput<UsbInput>(type, text, index)};
    };
    if (command.name == "volume") {
        return one(UsbInput::Type::Volume, {}, std::clamp(command.value, 0, 100));
    }
    if (command.name == "configuration.source") {
        return one(UsbInput::Type::ChooseSource);
    }
    if (command.name == "configuration.dossiers") {
        return one(UsbInput::Type::ManageKeys);
    }
    if (command.name == "volume.pas") {
        return one(UsbInput::Type::Wheel, "slider", -command.value);   // molette vers le haut : plus fort
    }
    if (command.name == "liste.defiler") {
        return one(UsbInput::Type::Wheel, "queue", command.value);
    }
    const Window& window = state.window;
    if (window.kind == WindowKind::None) {
        return {};
    }
    if (window.kind == WindowKind::Covers) {
        // L'album central se lance, un voisin vient au centre
        if (command.name == "fenetre.choisir" && command.value >= 0 &&
            command.value < static_cast<int>(window.items.size())) {
            const std::string target = "carousel:item:" + std::to_string(command.value - window.selected);
            return touch<UsbInput>(target.c_str(), Phase::Tap);
        }
        if (command.name == "fenetre.defiler") {
            return one(UsbInput::Type::Wheel, "carousel", command.value);
        }
        if (command.name == "fenetre.fermer") {
            return touch<UsbInput>("carousel", Phase::Tap);
        }
    }
    if (command.name == "fenetre.choisir" && window.kind == WindowKind::List) {
        if (command.value < 0 || command.value >= static_cast<int>(window.items.size())) {
            return {};
        }
        // L'appareil reçoit la ligne touchée par rapport à la sélection ; zéro la valide
        const int offset = command.value - window.selected;
        std::vector<UsbInput> inputs = touch<UsbInput>("lcd", Phase::Tap, offset);
        if (offset != 0) {
            const std::vector<UsbInput> confirm = touch<UsbInput>("lcd", Phase::Tap, 0);
            inputs.insert(inputs.end(), confirm.begin(), confirm.end());
        }
        return inputs;
    }
    if (command.name == "fenetre.defiler" && window.kind == WindowKind::List) {
        // Une ligne par évènement : l'appareil n'en lit que le sens
        std::vector<UsbInput> inputs;
        for (int i = 0; i < std::abs(command.value); ++i) {
            inputs.push_back(makeInput<UsbInput>(UsbInput::Type::Wheel, "lcd", command.value > 0 ? 1 : -1));
        }
        return inputs;
    }
    if (command.name == "fenetre.fermer") {
        return one(UsbInput::Type::Key, "Escape");
    }
    if (command.name == "fenetre.valider") {
        return one(UsbInput::Type::Key, "Enter");
    }
    if (command.name == "fenetre.saisie") {
        return one(UsbInput::Type::Key, command.text);
    }
    if (command.name == "fenetre.effacer") {
        return one(UsbInput::Type::Key, "Backspace");
    }
    return {};
}

} // namespace cdpstyle
