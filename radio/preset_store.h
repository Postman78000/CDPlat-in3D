#pragma once

// État persistant du tuner : mémoires, volume, pays, dernière station (§3.11)

#include "station.h"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace webradio {

constexpr int kPresets = 8;

struct RadioState {
    int volume{42};
    bool muted{false};
    std::string activeCountry;               // vide : pays de prédilection
    std::optional<Station> lastStation;
    bool autoResume{true};
    std::array<std::optional<Station>, kPresets> presets;

    // Mémoire (0 à 7) contenant cette station ; -1 sinon
    int presetOf(const std::string& uuid) const;
};

class PresetStore {
public:
    explicit PresetStore(std::filesystem::path file) : file_(std::move(file)) {}

    // Fichier absent : valeurs par défaut. Fichier illisible : renommé en
    // « .corrompu », valeurs par défaut, et `warning` décrit le problème
    RadioState load(std::string& warning) const;
    bool save(const RadioState& state) const;

private:
    std::filesystem::path file_;
};

} // namespace webradio
