#pragma once

// État persistant du tuner : mémoires, volume, pays, dernière station (§3.11).
// Domaine « radio » de la base unique de l'utilisateur (issue #26) : tables radio_state,
// radio_stations et radio_presets. L'ancien fichier `etat.json` est importé une fois, puis laissé
// en place. Ne dépend ni du lecteur de CD ni du lecteur USB.

#include "station.h"

#include <array>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace cdp {
class UserDb;
}

namespace webradio {

constexpr int kPresets = 64;      // l'interface à styles en montre 16 par page ; les autres, les 8 premières

struct RadioState {
    int volume{50};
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
    // `dbFile` : la base SQLite ; vide, la base unique de l'utilisateur. `legacyFile` : ancien
    // état JSON, importé à la première ouverture de la base (vide : aucun)
    explicit PresetStore(std::filesystem::path dbFile = {}, std::filesystem::path legacyFile = {});
    ~PresetStore();
    PresetStore(const PresetStore&) = delete;
    PresetStore& operator=(const PresetStore&) = delete;

    // Rien d'enregistré : valeurs par défaut. Base indisponible ou ancien fichier illisible :
    // valeurs par défaut, et `warning` décrit le problème
    RadioState load(std::string& warning) const;
    bool save(const RadioState& state) const;

    // Ferme la connexion (tests qui effacent leur dossier) ; elle se rouvre à la demande
    void close() const;

    // Analyse l'ancien format JSON (version 1) ; false s'il est illisible
    static bool parseLegacy(const std::string& content, RadioState& state);

private:
    cdp::UserDb* database(std::string& warning) const;

    std::filesystem::path dbFile_;
    std::filesystem::path legacyFile_;
    mutable std::mutex mutex_;
    mutable std::unique_ptr<cdp::UserDb> db_;
};

} // namespace webradio
