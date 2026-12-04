#pragma once

// Durées et pas des contrôleurs (commun/delais.json), sans valeur par défaut dans le code.

#include <chrono>

namespace cdpack {

using Ms = std::chrono::milliseconds;

struct CdDelays {
    Ms longPress{};
    Ms momentaryPulse{};
    Ms powerOffCountdown{};
    Ms powerOnDetect{};
    Ms btListenWindow{};
    Ms btBlink{};
    Ms btPopupTimeout{};
    Ms btListGuard{};
    Ms message{};
    Ms spectrum{};
};

struct TunerDelays {
    Ms longPress{};
    Ms tune{};
    Ms message{};
    Ms recordLed{};
    Ms splash{};
    Ms save{};
    int fastNotches{};
    int fastStep{};
    int notchDegrees{};
};

struct UsbDelays {
    Ms idleReturn{};
    Ms resumePrompt{};
    Ms volumeShown{};
    Ms errorShown{};
    Ms typedKeep{};
    Ms longPress{};
    Ms resumeSave{};
    Ms spectrum{};
    Ms indexRefresh{};
    int volumeStep{};
};

struct Delays {
    CdDelays cd;
    TunerDelays tuner;
    UsbDelays usb;
};

const Delays& delays();

} // namespace cdpack
