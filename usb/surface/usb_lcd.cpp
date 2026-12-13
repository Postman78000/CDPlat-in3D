#include "usb_lcd.h"

#include "plugins/common/text_utils.h"
#include "usb/messages/messages.h"

#include <algorithm>
#include <cstdio>

namespace usbsurf {

using cdpusb::Screen;
using cdpusb::UsbView;

std::string lcdText(const std::string& utf8) {
    std::string text = utf8;
    const auto replace = [&text](const std::string& from, const char* to) {
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + 1)) {
            text.replace(at, from.size(), to);
        }
    };
    replace("\xC2\xB7", "-");           // ·
    replace("\xE2\x80\x94", "-");       // —
    replace("\xE2\x80\xA6", "...");     // …
    replace("\xE2\x80\x93", "-");       // –
    return cdpui::toLcdAscii(text);
}

namespace {

std::string two(int value) {
    char text[16];
    std::snprintf(text, sizeof(text), "%02d", value);
    return text;
}

using cdpusb::message;

std::string shuffleWord(int mode) {
    return mode == 1   ? message("afficheur.aleatoire.pistes")
           : mode == 2 ? message("afficheur.aleatoire.albums")
                       : std::string();
}

std::string repeatWord(int mode) {
    return mode == 1   ? message("afficheur.repetition.piste")
           : mode == 2 ? message("afficheur.repetition.portee")
                       : std::string();
}

// « 3 pistes - 12:34 » : nombre de pistes et durée totale de la portée
std::string scopeSummary(const UsbView& v) {
    std::string out = message(v.trackCount > 1 ? "afficheur.pistes.plusieurs" : "afficheur.pistes.une",
                              {{"n", std::to_string(v.trackCount)}});
    if (v.totalSeconds > 0) {
        const long total = static_cast<long>(v.totalSeconds);
        char time[32];
        if (total >= 3600) {
            std::snprintf(time, sizeof(time), "%ld:%02ld:%02ld", total / 3600, (total / 60) % 60,
                          total % 60);
        } else {
            std::snprintf(time, sizeof(time), "%ld:%02ld", total / 60, total % 60);
        }
        out += " - ";
        out += time;
    }
    return out;
}

} // namespace

LcdFrame lcdFrame(const UsbView& v) {
    LcdFrame f;
    if (!v.power || v.screen == Screen::Standby) {
        return f;                                   // veille : tout est éteint
    }
    f.lit = true;
    // Le réglage du volume passe devant, quel que soit l'écran (EF-VOL-01, 05)
    if (v.volumeShown && v.screen != Screen::Error) {
        f.stateLeft = message(v.muted ? "afficheur.muet" : "afficheur.volume");
        f.text = v.muted ? "" : std::to_string(v.volume);
        f.bottom = Bottom::Bar;
        f.fraction = v.muted ? 0.0f : v.volume / 100.0f;
        return f;
    }
    switch (v.screen) {
    case Screen::NoKey:
        f.stateLeft = message("afficheur.sans_cle");
        f.bottom = Bottom::SpectrumOff;
        break;
    case Screen::Scanning:
        f.stateLeft = message("afficheur.scan.titre");
        f.text = message("afficheur.scan.detail",
                         {{"pistes", std::to_string(v.trackCount)}, {"albums", std::to_string(v.albumCount)}});
        f.scrolls = true;
        f.bottom = Bottom::ProgressIndeterminate;
        break;
    case Screen::Resume:
        f.stateLeft = message("afficheur.reprise.titre");
        f.text = v.resumeTitle + " - " + cdpusb::formatClock(v.resumePosition);
        f.scrolls = true;
        f.bottomLeft = message("afficheur.reprise.aide");
        f.bottom = Bottom::None;
        break;
    case Screen::Stopped:
        f.stateLeft = scopeSummary(v);
        f.text = v.scopeArtist;
        f.scrolls = true;
        f.bottom = Bottom::SpectrumOff;
        if (v.muted) {
            f.bottomRight = message("afficheur.muet");
        }
        break;
    case Screen::Playing: {
        f.stateLeft = two(v.number) + "/" + two(v.total) + " - " +
                      cdpusb::formatClock(v.position);
        f.blinkState = v.paused;
        f.stateRight = v.format;
        f.text = v.artist.empty() ? v.title : v.artist + " - " + v.title;
        f.scrolls = true;
        f.bottom = Bottom::Spectrum;
        std::string tags;
        const auto add = [&tags](const std::string& word) {
            if (!word.empty()) {
                tags += (tags.empty() ? "" : "  ") + word;
            }
        };
        add(shuffleWord(v.shuffle));
        add(repeatWord(v.repeat));
        if (!v.replayGain.empty() && v.replayGain != "OFF") {
            add(message("afficheur.replaygain", {{"mode", v.replayGain}}));
        }
        f.bottomLeft = tags;
        f.bottomRight = v.muted ? message("afficheur.muet") : std::string();
        f.playing = true;
        f.trackLine = message("afficheur.piste", {{"n", two(v.number)}, {"total", two(v.total)}});
        f.artist = v.artist;
        f.title = v.title;
        f.album = v.album;
        f.tags = tags;
        f.elapsed = cdpusb::formatClock(v.position);
        if (v.duration > 0) {
            f.remaining = "-" + cdpusb::formatClock(std::max(0.0, v.duration - v.position));
            f.progress = static_cast<float>(std::clamp(v.position / v.duration, 0.0, 1.0));
        }
        break;
    }
    case Screen::Navigation:
        f.stateLeft = v.navLevel;
        if (v.navCount > 0 && v.navSelected >= 0 &&
            v.navSelected < static_cast<int>(v.navEntries.size())) {
            f.text = v.navEntries[static_cast<size_t>(v.navSelected)];
        }
        f.framed = true;
        f.scrolls = true;
        f.bottomLeft = std::to_string(v.navPosition) + "/" + std::to_string(v.navCount);
        f.bottomRight = v.navTyped;
        // La suite de la liste, sous l'élément sélectionné
        for (size_t i = static_cast<size_t>(std::max(0, v.navSelected + 1)); i < v.navEntries.size(); ++i) {
            f.list.push_back(v.navEntries[i]);
        }
        break;
    case Screen::SourceSelect: {
        f.stateLeft = message("afficheur.source.titre");
        if (v.sourceSelected >= 0 && v.sourceSelected < static_cast<int>(v.sources.size())) {
            const cdpusb::SourceEntryView& e = v.sources[static_cast<size_t>(v.sourceSelected)];
            f.text = e.add ? message("afficheur.source.ajouter") : e.label;
            f.framed = true;
            f.scrolls = true;
            f.stateRight = e.add ? std::string()
                           : message(e.kind == cdpusb::UsbKey::Kind::Physical  ? "afficheur.source.type.usb"
                                     : e.kind == cdpusb::UsbKey::Kind::Network ? "afficheur.source.type.reseau"
                                                                               : "afficheur.source.type.dossier");
            f.bottomLeft = e.online || e.add ? std::string() : message("afficheur.source.hors_ligne");
        }
        for (size_t i = static_cast<size_t>(std::max(0, v.sourceSelected + 1)); i < v.sources.size(); ++i) {
            f.list.push_back(v.sources[i].add ? message("afficheur.source.ajouter") : v.sources[i].label);
        }
        f.bottomRight = std::to_string(v.sourceSelected + 1) + "/" + std::to_string(v.sources.size());
        break;
    }
    case Screen::Bluetooth: {
        f.stateLeft = message("afficheur.bluetooth.titre");
        if (v.btLoading || v.btEntries.empty()) {
            f.text = message("afficheur.bluetooth.recherche");
            break;
        }
        if (v.btSelected >= 0 && v.btSelected < static_cast<int>(v.btEntries.size())) {
            f.text = v.btEntries[static_cast<size_t>(v.btSelected)];
            f.framed = true;
            f.scrolls = true;
        }
        for (size_t i = static_cast<size_t>(std::max(0, v.btSelected + 1)); i < v.btEntries.size(); ++i) {
            f.list.push_back(v.btEntries[i]);
        }
        f.bottomRight = std::to_string(v.btSelected + 1) + "/" + std::to_string(v.btEntries.size());
        break;
    }
    case Screen::SourceMenu: {
        f.stateLeft = message("afficheur.menu_cle.titre");
        f.stateRight = v.menuKeyName;
        if (v.menuSelected >= 0 && v.menuSelected < static_cast<int>(v.menuEntries.size())) {
            f.text = v.menuEntries[static_cast<size_t>(v.menuSelected)];
            f.framed = true;
        }
        for (size_t i = static_cast<size_t>(std::max(0, v.menuSelected + 1)); i < v.menuEntries.size(); ++i) {
            f.list.push_back(v.menuEntries[i]);
        }
        f.bottomRight = std::to_string(v.menuSelected + 1) + "/" + std::to_string(v.menuEntries.size());
        break;
    }
    case Screen::Rename: {
        f.stateLeft = message("afficheur.renommer.titre");
        // La fin du texte reste visible pendant la saisie : 22 caractères tiennent sur la ligne
        std::string shown = lcdText(v.renameText);
        constexpr size_t kVisible = 21;
        if (shown.size() > kVisible) {
            shown = shown.substr(shown.size() - kVisible);
        }
        f.text = shown + "_";
        f.bottomLeft = message("afficheur.renommer.aide");
        f.bottomRight = std::to_string(v.renameText.size()) + "/30";
        break;
    }
    case Screen::DecoderHelp: {
        // Titre en rouge, puis les lignes du message ; Lecture ferme. Un avis reste à la couleur
        // de l'afficheur
        f.error = !v.helpNotice;
        // Toutes les lignes du message sont en petits caractères, comme les listes : la première en
        // grand était coupée quand elle dépassait la largeur de l'afficheur
        if (!v.helpLines.empty()) {
            f.stateLeft = v.helpLines[0];
        }
        for (size_t i = 1; i < v.helpLines.size() && f.list.size() < 6; ++i) {
            f.list.push_back(v.helpLines[i]);
        }
        f.bottomRight = message("afficheur.popup.ok");
        break;
    }
    case Screen::Error:
        f.error = true;
        f.stateLeft = v.errorTitle;
        f.text = v.errorDetail;
        f.scrolls = true;
        break;
    case Screen::Carousel: {
        // Sous le carrousel : l'album central et sa place dans la liste
        f.stateLeft = message("navigation.niveau.albums");
        for (const cdpusb::CarouselItemView& item : v.carousel.items) {
            if (item.offset == 0) {
                f.text = item.artist + " - " + item.album;
                f.scrolls = true;
            }
        }
        f.bottomRight = std::to_string(v.carousel.position + 1) + "/" + std::to_string(v.carousel.count);
        break;
    }
    case Screen::Standby:
        break;
    }
    return f;
}

} // namespace usbsurf
