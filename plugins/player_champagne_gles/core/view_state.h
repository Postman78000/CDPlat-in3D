#pragma once

// Modèle de vue de UiController, sous forme typée

#include <nlohmann/json.hpp>

#include <map>
#include <string>
#include <vector>

namespace cdp3d {

struct ButtonState {
    bool on{false};
    bool enabled{false};
    bool blinking{false};
};

struct BtItem {
    std::string label;
    bool connected{false};
};

struct ViewState {
    bool power{false};
    int powerOffCountdownMs{0};
    std::map<std::string, ButtonState> buttons;

    std::string lcdTop, lcdBottom;
    bool lcdMessage{false};
    bool lcdEnabled{false};
    bool lcdHidden{false};

    int volume{100};
    bool muted{false};
    bool volumeEnabled{false};
    bool sliderHeld{false};   // renseigné par l'hôte, pas par le modèle

    bool eqEnabled{false};
    bool coverVisible{false};

    bool btVisible{false};
    bool btLoading{false};
    std::vector<BtItem> btItems;
    int btSelected{-1};

    bool pinVisible{false};
    std::string pinDigits;

    bool irVisible{false};
    bool irDecision{false};
    std::string irQuestion, irStatus;

    bool popupVisible() const { return btVisible || pinVisible || irVisible; }
    ButtonState button(const std::string& name) const {
        const auto it = buttons.find(name);
        return it == buttons.end() ? ButtonState{} : it->second;
    }

    static ViewState fromJson(const nlohmann::json& model);
};

// Première ligne affichée de la liste : la sélection reste au centre
int firstVisibleItem(int itemCount, int selected, int lineCount);

} // namespace cdp3d
