#pragma once

// Fenêtre de l'égaliseur, tenue par l'hôte : elle traduit les réglages de core/equalizer.h vers
// la fenêtre du contrat et applique les commandes du style à ceux de l'appareil affiché

#include "core/equalizer.h"
#include "style/contrat/contract.h"

#include <chrono>

namespace cdpstyle {

class EqWindow {
public:
    using Clock = std::chrono::steady_clock;

    void open(cdp::EqDevice device);        // relit les réglages enregistrés
    void close();                           // enregistre ce qui ne l'est pas encore
    bool isOpen() const { return open_; }
    cdp::EqDevice device() const { return device_; }
    Window window(Clock::time_point now) const;
    void handle(const Command& command, Clock::time_point now);
    void key(const std::string& name, Clock::time_point now);

private:
    void setBand(int band, float db);
    void save();
    void say(const std::string& text, Clock::time_point now);

    bool open_{false};
    bool picking_{false};       // liste des styles de musique affichée
    bool changed_{false};
    cdp::EqDevice device_{cdp::EqDevice::Cd};
    int focus_{15};
    std::string message_;
    Clock::time_point until_{};
};

} // namespace cdpstyle
