#pragma once

// Page 2D du tuner (§4.10) : description de la façade, état à afficher et gestes
// du doigt. Aucune règle n'est réécrite en JavaScript : la page transmet des
// positions, et les mêmes contacts et la même logique qu'en 3D les traitent

#include "radio/surface/radio_interaction.h"
#include "radio/ui/radio_ui_controller.h"

#include <nlohmann/json.hpp>

#include <deque>
#include <mutex>
#include <string>

namespace radio2d {

class RadioWebModel {
public:
    RadioWebModel(radio3d::FacadeLayout layout, std::string finish);

    // Mise en page, couleurs, échelle des instruments et popups
    std::string layoutJson() const;

    // Gestes venus de la page, depuis n'importe quel thread. phase : « down »,
    // « move », « up » ou « cancel » ; coordonnées de la scène 1024x600
    void pointer(const std::string& phase, float x, float y);
    void wheel(float x, float y, int direction);
    void key(const std::string& name, bool ctrl, bool shift);

    // Transmet les gestes à la logique d'écran, depuis le thread de tick()
    void process(const webradio::RadioView& view, webradio::RadioUiController& controller);

    // Modèle de vue, textes de l'afficheur et angles des instruments
    nlohmann::json state(const webradio::RadioView& view) const;

private:
    struct Gesture {
        std::string kind;
        float x{0}, y{0};
        int direction{0};
        std::string key;
        bool ctrl{false}, shift{false};
    };
    void push(Gesture gesture);

    radio3d::FacadeLayout layout_;
    std::string finish_;
    radio3d::FlatProjection projection_;
    radio3d::RadioInteraction interaction_;
    std::mutex mutex_;
    std::deque<Gesture> gestures_;
};

} // namespace radio2d
