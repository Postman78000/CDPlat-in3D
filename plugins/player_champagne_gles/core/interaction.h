#pragma once

// Contacts (picking par projection) et gestes -> UiInput. Sans GPU ni SDL.

#include "gles_core/camera.h"
#include "popup_layout.h"
#include "view_state.h"
#include "../../player_champagne_web/ui_controller.h"

#include <string>
#include <vector>

namespace cdp3d {

class Interaction {
public:
    Interaction(const SceneLayout& layout, const Scene3dConfig& config);

    // Positions en coordonnées de scène (voir Viewport::toScene)
    void pointerDown(Point screen, const ViewState& view, const Camera& camera,
                     std::vector<cdpui::UiInput>& out);
    void pointerMove(Point screen, const Camera& camera, std::vector<cdpui::UiInput>& out);
    void pointerUp(Point screen, const ViewState& view, const Camera& camera,
                   std::vector<cdpui::UiInput>& out);
    void pointerCancel(std::vector<cdpui::UiInput>& out);
    // direction > 0 : vers le bas de la liste
    void wheel(Point screen, int direction, const ViewState& view, const Camera& camera,
               std::vector<cdpui::UiInput>& out) const;

    // Widget ou touche de popup visé ; chaîne vide si rien
    std::string hitTest(Point screen, const ViewState& view, const Camera& camera) const;

    // Élément enfoncé, pour le retour visuel local : nom de bouton ou id de touche
    const std::string& pressed() const { return pressed_; }
    bool pointerActive() const { return active_; }
    // Le curseur de volume est tenu : la poignée suit le geste
    bool sliderHeld() const { return active_ && kind_ == Kind::Slider; }

    const PopupLayouts& popups() const { return popups_; }

private:
    enum class Kind { None, Widget, PopupKey, BtList, Slider };

    SceneLayout layout_;
    ButtonShape shape_;
    PopupLayouts popups_;

    bool active_{false};
    Kind kind_{Kind::None};
    std::string captured_;
    std::string pressed_;
    float dragY_{0};
    float dragRemainder_{0};
    float sliderStartY_{0};
    int sliderStartVolume_{0};
    int sliderLast_{0};
    bool dragMoved_{false};
};

} // namespace cdp3d
