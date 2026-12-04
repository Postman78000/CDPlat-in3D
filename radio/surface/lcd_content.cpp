#include "lcd_content.h"

#include "plugins/common/text_utils.h"
#include "plugins/common/ui_pack/messages.h"

namespace radio3d {

std::string lcdText(const std::string& utf8) {
    std::string text = utf8;
    const auto replace = [&text](const std::string& from, const char* to) {
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + 1)) {
            text.replace(at, from.size(), to);
        }
    };
    replace("\xC2\xB7", "-");           // ·
    replace("\xE2\x86\x90", "<");       // ←
    return cdpui::toLcdAscii(text);
}

LcdContent lcdContent(const webradio::RadioView& view, const FacadeLayout& layout) {
    LcdContent out;
    if (!view.power) {
        return out;
    }
    const bool dial = layout.first(Kind::Dial) != nullptr;
    const bool live = view.state == webradio::StreamState::Live;
    // Message prioritaire ; le volume s'y affiche si la façade n'a pas de
    // chiffres à côté du bouton
    std::string message = view.message;
    if (message.empty() && !layout.first(Kind::VolumeValue)) {
        message = view.volumeMessage;
    }
    out.message = lcdText(message);
    if (!view.splash) {
        std::string left = view.position;
        if (layout.lcd.buffer >= 0) {
            left += " > " + view.stateText;
        } else if (dial) {
            if (!live) {
                left = view.stateText;
            } else if (view.position.empty() || view.position[0] != 'P') {
                left = view.genre;
            } else {
                left += " \xC2\xB7 " + view.genre;
            }
        } else {
            left += " \xC2\xB7 " + (live ? view.genre : view.stateText);
        }
        out.stateLeft = lcdText(left);
        out.stateRight = lcdText(view.format);
        if (dial && view.bandIndex >= 0) {
            out.stateCenter = "< " + std::to_string(view.bandIndex + 1) + " / " +
                              std::to_string(view.bandSize) + " >";
        }
    }
    out.name = lcdText(view.station);
    out.title = lcdText(view.title);
    out.details = lcdText(view.details);
    return out;
}

std::string networkLegend(const webradio::RadioView& view, int bars) {
    if (!view.power) {
        return cdpack::text("tuner.afficheur.reseau.wifi");
    }
    std::string legend = webradio::linkName(view.link);
    if (view.link != webradio::LinkType::Offline) {
        legend += " \xC2\xB7 " + cdpack::text("tuner.afficheur.reseau.barres", {{"n", std::to_string(bars)}});
    }
    return legend;
}

std::string presetLegend(const std::string& genre) {
    return genre.size() > 8 && genre.compare(0, 5, "CLASS") == 0 ? cdpack::text("tuner.afficheur.classique")
                                                                  : genre;
}

} // namespace radio3d
