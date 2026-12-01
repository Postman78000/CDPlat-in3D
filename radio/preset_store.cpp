#include "preset_store.h"

#include "config.h"
#include "files.h"
#include "core/platform_paths.h"

#include <algorithm>
#include <system_error>

namespace fs = std::filesystem;

namespace webradio {

int RadioState::presetOf(const std::string& uuid) const {
    if (uuid.empty()) {
        return -1;
    }
    for (int i = 0; i < kPresets; ++i) {
        if (presets[i] && presets[i]->uuid == uuid) {
            return i;
        }
    }
    return -1;
}

namespace {

std::optional<Station> station(const nlohmann::json& value) {
    const Station s = Station::fromJson(value);
    return s.valid() ? std::optional<Station>(s) : std::nullopt;
}

} // namespace

RadioState PresetStore::load(std::string& warning) const {
    warning.clear();
    RadioState state;
    std::string content;
    std::error_code code;
    if (!fs::exists(file_, code)) {
        return state;
    }
    nlohmann::json root;
    if (readFile(file_, content)) {
        root = nlohmann::json::parse(content, nullptr, false);
    }
    const bool valid = root.is_object() && root.value("version", nlohmann::json()) == 1;
    if (!valid) {
        fs::path broken = file_;
        broken += ".corrompu";
        fs::rename(file_, broken, code);
        warning = "état du tuner illisible, valeurs par défaut (ancien fichier : " +
                  cdp::pathToUtf8(broken) + ")";
        return state;
    }
    const auto get = [&](const char* key) {
        const auto it = root.find(key);
        return it == root.end() ? nlohmann::json() : *it;
    };
    if (get("volume").is_number_integer()) {
        state.volume = std::clamp(get("volume").get<int>(), 0, 100);
    }
    if (get("muet").is_boolean()) {
        state.muted = get("muet").get<bool>();
    }
    if (get("pays_actif").is_string() && isCountryCode(get("pays_actif").get<std::string>())) {
        state.activeCountry = get("pays_actif").get<std::string>();
    }
    if (get("reprise_auto").is_boolean()) {
        state.autoResume = get("reprise_auto").get<bool>();
    }
    state.lastStation = station(get("derniere_station"));
    const nlohmann::json presets = get("memoires");
    if (presets.is_array()) {
        for (int i = 0; i < kPresets && i < static_cast<int>(presets.size()); ++i) {
            state.presets[i] = station(presets[i]);
        }
    }
    return state;
}

bool PresetStore::save(const RadioState& state) const {
    const auto json = [](const std::optional<Station>& s) {
        return s ? s->toJson() : nlohmann::json();
    };
    nlohmann::json presets = nlohmann::json::array();
    for (const auto& preset : state.presets) {
        presets.push_back(json(preset));
    }
    const nlohmann::json root = {{"version", 1},
                                 {"volume", state.volume},
                                 {"muet", state.muted},
                                 {"pays_actif", state.activeCountry},
                                 {"derniere_station", json(state.lastStation)},
                                 {"reprise_auto", state.autoResume},
                                 {"memoires", presets}};
    // Les textes de l'annuaire peuvent contenir des octets invalides
    return writeFileAtomic(file_,
                           root.dump(2, ' ', false, nlohmann::json::error_handler_t::replace));
}

} // namespace webradio
