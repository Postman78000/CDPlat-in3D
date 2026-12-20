#pragma once

// Extinction de l'appareil après l'arrêt par la touche marche, réservée au Raspberry Pi

#include <chrono>
#include <cstdlib>
#include <fstream>
#include <string>
#ifndef _WIN32
#include <sys/utsname.h>
#endif

namespace cdp {

// Extinction différée : l'appareil passé de marche à arrêt arme un délai, que toute remise en
// marche annule. Un changement d'appareil (« id ») n'est pas une extinction
class PowerOffTimer {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::chrono::seconds kDelay{5};

    // Vrai une seule fois, quand l'appareil est resté éteint pendant tout le délai
    bool update(const std::string& id, bool on, Clock::time_point now) {
        if (on) {
            deadline_ = {};
        } else if (on_ && id == id_) {
            deadline_ = now + kDelay;
        }
        id_ = id;
        on_ = on;
        if (deadline_ == Clock::time_point{} || now < deadline_) {
            return false;
        }
        deadline_ = {};
        return true;
    }

private:
    std::string id_;
    bool on_{false};
    Clock::time_point deadline_{};
};

inline bool onRaspberryPi(const char* modelFile = "/proc/device-tree/model") {
    std::ifstream in(modelFile);
    std::string model;
    std::getline(in, model);
    return model.find("Raspberry Pi") != std::string::npos;
}

// Zero, Zero W et Pi 1 (ARMv6) : trop faibles pour l'analyseur de spectre, y compris avec le
// paquet installé sur Raspberry Pi OS
inline bool onArmv6() {
#ifndef _WIN32
    utsname info{};
    return uname(&info) == 0 && std::string(info.machine).rfind("armv6", 0) == 0;
#else
    return false;
#endif
}

// Arrêt propre : systemd sur Raspberry Pi OS, « poweroff » de l'image embarquée sinon
inline bool powerOffSystem() {
    return std::system("if command -v systemctl >/dev/null 2>&1; then systemctl poweroff; "
                       "else poweroff; fi") == 0;
}

} // namespace cdp
