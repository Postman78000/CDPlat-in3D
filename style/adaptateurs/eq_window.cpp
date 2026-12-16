#include "eq_window.h"

#include "plugins/common/ui_pack/key_bindings.h"
#include "plugins/common/ui_pack/messages.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace cdpstyle {
namespace {

std::string decibels(float db) {
    char text[24];
    std::snprintf(text, sizeof(text), db > 0 ? "+%.1f" : "%.1f", static_cast<double>(db));
    std::string out = text;
    std::replace(out.begin(), out.end(), '.', ',');
    return out;
}

std::string styleName(int style) {
    return cdpack::text("egaliseur.style." + std::string(cdp::eqStyleId(style)));
}

} // namespace

void EqWindow::open(cdp::EqDevice device) {
    device_ = device;
    cdp::syncEqualizerFromDisk(device_);
    open_ = true;
    picking_ = changed_ = false;
    message_.clear();
}

void EqWindow::close() {
    if (open_) {
        save();
    }
    open_ = picking_ = false;
}

void EqWindow::save() {
    if (changed_) {
        cdp::saveEqualizerToDisk(device_);
        changed_ = false;
    }
}

void EqWindow::say(const std::string& text, Clock::time_point now) {
    message_ = text;
    until_ = now + std::chrono::milliseconds(2500);
}

void EqWindow::setBand(int band, float db) {
    if (band < 0 || band >= cdp::kEqBands) {
        return;
    }
    cdp::equalizerSettings(device_).setGain(band, std::fabs(db) < cdp::kEqStepDb ? 0.0f : db);
    focus_ = band;
    changed_ = true;
    message_.clear();
}

Window EqWindow::window(Clock::time_point now) const {
    Window w;
    if (!open_) {
        return w;
    }
    const cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    w.kind = WindowKind::Equalizer;
    const char* legend = device_ == cdp::EqDevice::Cd      ? "commun.legende.cd"
                         : device_ == cdp::EqDevice::Tuner ? "commun.legende.tuner"
                                                           : "commun.legende.usb";
    w.title = cdpack::text("egaliseur.titre_style", {{"style", cdpack::text(legend)}});
    w.enabled = settings.enabled();
    w.selected = focus_;
    w.range = static_cast<int>(cdp::kEqRangeDb * 10);
    for (int band = 0; band < cdp::kEqBands; ++band) {
        w.levels.push_back(static_cast<int>(std::lround(settings.gain(band) * 10)));
        w.items.push_back({"", cdp::eqBandLabel(band), "", false, true});
    }
    w.lines.push_back(!message_.empty() && now < until_
                          ? message_
                          : cdpack::text("egaliseur.valeur", {{"freq", cdp::eqBandLabel(focus_)},
                                                              {"gain", decibels(settings.gain(focus_))}}));
    for (int style = 0; picking_ && style < cdp::kEqStyleCount; ++style) {
        w.choices.push_back(styleName(style));
    }
    return w;
}

void EqWindow::handle(const Command& command, Clock::time_point now) {
    if (!open_) {
        return;
    }
    cdp::EqualizerSettings& settings = cdp::equalizerSettings(device_);
    const std::string& name = command.name;
    if (name == "egaliseur.bande") {
        // Le doigt glisse : enregistré seulement quand il se lève
        if (command.phase == Phase::Release || command.phase == Phase::Cancel) {
            save();
        } else {
            setBand(command.value, static_cast<float>(std::atoi(command.text.c_str())) / 10.0f);
        }
        return;
    }
    if (command.phase != Phase::Tap) {
        return;
    }
    if (name == "egaliseur.plat") {
        settings.reset();
        changed_ = true;
    } else if (name == "egaliseur.actif") {
        settings.setEnabled(!settings.enabled());
        changed_ = true;
    } else if (name == "egaliseur.styles") {
        picking_ = !picking_;
    } else if (name == "egaliseur.style") {
        if (command.value >= 0 && command.value < cdp::kEqStyleCount) {
            settings.setGains(cdp::eqStyleGains(command.value));
            settings.setEnabled(true);
            changed_ = true;
            say(styleName(command.value), now);
        }
        picking_ = false;
    } else if (name == "egaliseur.enregistrer") {
        cdp::saveEqualizerToDisk(device_);
        say(cdpack::text(cdp::savePreset(device_) ? "egaliseur.enregistre" : "egaliseur.erreur"), now);
    } else if (name == "egaliseur.lire") {
        if (!cdp::presetExists(device_)) {
            say(cdpack::text("egaliseur.preset_absent"), now);
        } else if (cdp::loadPreset(device_)) {
            changed_ = true;
            say(cdpack::text("egaliseur.charge"), now);
        } else {
            say(cdpack::text("egaliseur.erreur"), now);
        }
    } else if (name == "fenetre.defiler") {
        // Molette sur la fenêtre : le curseur choisi monte ou descend
        setBand(focus_, settings.gain(focus_) - static_cast<float>(command.value) * cdp::kEqStepDb);
    } else if (name == "fenetre.fermer") {
        if (picking_) {
            picking_ = false;
        } else {
            close();
        }
        return;
    }
    save();
}

void EqWindow::key(const std::string& name, Clock::time_point now) {
    const std::string action = cdpack::keyCommand("egaliseur", "fenetre", name);
    const auto send = [&](const char* command, int value) {
        handle({command, Phase::Tap, value, {}}, now);
    };
    const float gain = cdp::equalizerSettings(device_).gain(focus_);
    if (action == "fermer") {
        send("fenetre.fermer", 0);
    } else if (action == "precedent" || action == "suivant") {
        focus_ = std::clamp(focus_ + (action == "suivant" ? 1 : -1), 0, cdp::kEqBands - 1);
        message_.clear();
    } else if (action == "plus" || action == "moins") {
        send("fenetre.defiler", action == "plus" ? -1 : 1);
    } else if (action == "zero") {
        setBand(focus_, 0);
        save();
    } else if (action == "plat") {
        send("egaliseur.plat", static_cast<int>(gain));
    }
}

} // namespace cdpstyle
