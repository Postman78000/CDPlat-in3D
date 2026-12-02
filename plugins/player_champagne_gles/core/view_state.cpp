#include "view_state.h"

#include <algorithm>

using json = nlohmann::json;

namespace cdp3d {

ViewState ViewState::fromJson(const json& model) {
    ViewState v;
    v.power = model.at("power").get<bool>();
    v.powerOffCountdownMs = model.at("powerOffCountdownMs").get<int>();
    for (const auto& item : model.at("buttons").items()) {
        v.buttons[item.key()] = {item.value().at("on").get<bool>(),
                                 item.value().at("enabled").get<bool>(),
                                 item.value().at("blinking").get<bool>()};
    }
    if (model.contains("volume")) {
        const json& volume = model.at("volume");
        v.volume = volume.at("value").get<int>();
        v.muted = volume.at("muted").get<bool>();
        v.volumeEnabled = volume.at("enabled").get<bool>();
    }
    const json& lcd = model.at("lcd");
    v.lcdTop = lcd.at("top").get<std::string>();
    v.lcdBottom = lcd.at("bottom").get<std::string>();
    v.lcdMessage = lcd.at("message").get<bool>();
    v.lcdEnabled = lcd.at("enabled").get<bool>();
    v.lcdHidden = lcd.at("hidden").get<bool>();
    v.eqEnabled = model.at("eq").at("enabled").get<bool>();
    v.coverVisible = model.at("cover").at("visible").get<bool>();

    const json& popups = model.at("popups");
    const json& bt = popups.at("bt");
    v.btVisible = bt.at("visible").get<bool>();
    v.btLoading = bt.at("mode").get<std::string>() == "loading";
    for (const json& item : bt.at("items")) {
        v.btItems.push_back({item.at("label").get<std::string>(),
                             item.at("connected").get<bool>()});
    }
    v.btSelected = bt.at("selected").get<int>();
    const json& pin = popups.at("pin");
    v.pinVisible = pin.at("visible").get<bool>();
    v.pinDigits = pin.at("digits").get<std::string>();
    const json& ir = popups.at("ir");
    v.irVisible = ir.at("visible").get<bool>();
    v.irDecision = ir.at("decision").get<bool>();
    v.irQuestion = ir.at("question").get<std::string>();
    v.irStatus = ir.at("status").get<std::string>();
    return v;
}

int firstVisibleItem(int itemCount, int selected, int lineCount) {
    const int center = lineCount / 2;
    const int last = std::max(0, itemCount - 1 - center);
    return std::min(std::max(selected - center, -center), last);
}

} // namespace cdp3d
