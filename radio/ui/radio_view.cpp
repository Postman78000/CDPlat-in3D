#include "radio_view.h"

namespace webradio {

std::string formatCount(int value) {
    std::string digits = std::to_string(value < 0 ? 0 : value);
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) {
        digits.insert(static_cast<size_t>(at), " ");
    }
    return digits;
}

nlohmann::json RadioView::toJson() const {
    nlohmann::json buttonsJson = nlohmann::json::object();
    for (const auto& [name, button] : buttons) {
        buttonsJson[name] = {
            {"pressed", button.pressed}, {"on", button.on}, {"enabled", button.enabled}};
    }
    nlohmann::json presetsJson = nlohmann::json::array();
    for (const PresetView& preset : presets) {
        presetsJson.push_back({{"filled", preset.filled},
                               {"active", preset.active},
                               {"genre", preset.genre},
                               {"name", preset.name},
                               {"uuid", preset.uuid},
                               {"logoBytes", preset.logo ? preset.logo->size() : size_t(0)},
                               {"longPress", preset.longPress}});
    }
    nlohmann::json zonesJson = nlohmann::json::array();
    for (const Zone& zone : zones) {
        zonesJson.push_back({{"genre", zone.genre}, {"first", zone.first}, {"count", zone.count}});
    }
    nlohmann::json countryItems = nlohmann::json::array();
    if (countries.visible) {
        for (const CountryItem& item : countries.items) {
            countryItems.push_back({{"code", item.code},
                                    {"name", item.name},
                                    {"count", formatCount(item.stationCount)},
                                    {"preferred", item.preferred}});
        }
    }
    return {{"power", power},
            {"state", streamStateName(state)},
            {"position", position},
            {"stateText", stateText},
            {"genre", genre},
            {"format", format},
            {"station", station},
            {"title", title},
            {"details", details},
            {"message", message},
            {"volumeMessage", volumeMessage},
            {"splash", splash},
            {"bufferPercent", bufferPercent},
            {"stereo", stereo},
            {"hd", hd},
            {"link", linkName(link)},
            {"networkBars", networkBars},
            {"quality", quality},
            {"wifiLed", wifiLed},
            {"streamLed", streamLed},
            {"recordLed", recordLed},
            {"volume", volume},
            {"muted", muted},
            {"bluetooth", bluetooth},
            {"buttons", buttonsJson},
            {"presets", presetsJson},
            {"country", country},
            {"bandIndex", bandIndex},
            {"bandSize", bandSize},
            {"zones", zonesJson},
            {"countries", {{"visible", countries.visible},
                           {"loading", countries.loading},
                           {"selected", countries.selected},
                           {"title", countries.title},
                           {"items", countryItems}}},
            {"search", {{"visible", search.visible},
                        {"loading", search.loading},
                        {"text", search.text},
                        {"matchCount", search.matchCount},
                        {"selected", search.selected},
                        {"stationName", search.stationName}}},
            {"filter", {{"text", filterText}, {"size", filterSize}}},
            {"decoder", {{"visible", decoder.visible}, {"lines", decoder.lines}}},
            {"stationUuid", stationUuid},
            {"stationTags", stationTags},
            {"spectrum", spectrum},
            {"stationAngle", stationAngle},
            {"vuLeftDb", vuLeftDb},
            {"vuRightDb", vuRightDb},
            {"dialPosition", dialPosition}};
}

} // namespace webradio
