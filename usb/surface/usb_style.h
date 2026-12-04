#pragma once

// Apparence de la scène du lecteur USB : appareils/usb/scene.json (jalon J4, EF-SCN-01, EF-SCN-06).
// Les hauteurs de dessin et de pointage viennent des mêmes champs.

namespace usbsurf {

struct UsbSceneStyle {
    float thickness{};
    float corner{};
    float lcdDepth{};
    float coverDepth{};
    float keyHeight{};        // touche (dessin et pointage)
    float modeHeight{};       // touche de mode (dessin et pointage)
    float travel{};
    float plateHeight{};
    float sliderHeight{};     // pointage du curseur de volume
    float muteHeight{};       // pointage de la touche muet
    double scrollPauseMs{};
    float scrollSpeed{};
    float spectrumFall{};
    double blinkLedMs{};
    double coverFadeMs{};
};

const UsbSceneStyle& usbStyle();

} // namespace usbsurf
