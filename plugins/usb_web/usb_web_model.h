#pragma once

// Page 2D du lecteur USB : description de la façade, état à afficher et gestes du doigt.
// Aucune règle n'est réécrite en JavaScript : la page transmet des positions de la
// scène, et les mêmes contacts, le même afficheur et la même logique qu'en 3D les
// traitent

#include "usb/surface/usb_interaction.h"
#include "usb/surface/usb_lcd.h"
#include "usb/ui/usb_input.h"
#include "usb/ui/usb_view.h"

#include <nlohmann/json.hpp>

#include <deque>
#include <functional>
#include <mutex>
#include <string>

namespace usb2d {

class UsbWebModel {
public:
    UsbWebModel(usbsurf::FacadeLayout layout, std::string finish);

    // Mise en page, couleurs et cotes de l'afficheur et du curseur
    std::string layoutJson() const;

    // Gestes venus de la page, depuis n'importe quel thread. phase : « down », « move »,
    // « up » ou « cancel » ; coordonnées de la scène 1024x600
    void pointer(const std::string& phase, float x, float y);
    void wheel(float x, float y, int direction);
    // Zone visible de la fenêtre, en coordonnées de la scène 1024x600 (elle déborde de la scène
    // quand la fenêtre n'a pas la même proportion) : le carrousel la remplit (issue #28)
    void setArea(float x, float y, float w, float h);

    // Transmet les gestes à la logique d'écran (`send` : UsbController::enqueueInput),
    // depuis le fil de tick()
    void process(const cdpusb::UsbView& view, const std::function<void(const cdpusb::UsbInput&)>& send);

    // Modèle de vue et contenu de l'afficheur
    nlohmann::json state(const cdpusb::UsbView& view) const;

private:
    struct Gesture {
        std::string kind;
        float x{0}, y{0};
        int direction{0};
    };
    void push(Gesture gesture);

    usbsurf::FacadeLayout layout_;
    std::string finish_;
    usbsurf::FlatProjection projection_;
    usbsurf::UsbInteraction interaction_;
    std::mutex mutex_;
    usbsurf::Rect area_;
    bool areaChanged_{false};
    std::deque<Gesture> gestures_;
    bool sliderHeld_{false};
};

} // namespace usb2d
