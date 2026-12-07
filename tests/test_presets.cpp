// État persistant du tuner : mémoires, fichier corrompu, qualité de réception
#include "test_check.h"

#include "radio/files.h"
#include "radio/network_status.h"
#include "radio/preset_store.h"
#include "radio/radio_setup.h"

#include <filesystem>

using namespace webradio;
namespace fs = std::filesystem;

int main() {
    const fs::path directory = fs::temp_directory_path() / "cdplat-test-memoires";
    fs::remove_all(directory);
    const fs::path file = directory / "etat.json";
    const PresetStore store(file);
    std::string warning;

    RadioState state = store.load(warning);
    CHECK(warning.empty() && state.volume == 50 && !state.muted && state.autoResume);
    CHECK(!state.lastStation && state.presetOf("a") == -1);

    Station station;
    station.uuid = "a";
    station.name = "Nocturne Jazz";
    station.url = "http://exemple/flux";
    station.genre = "JAZZ";
    state.presets[2] = station;
    state.lastStation = station;
    state.volume = 77;
    state.muted = true;
    state.activeCountry = "BE";
    state.autoResume = false;
    CHECK(store.save(state));
    CHECK(!fs::exists(directory / "etat.json.tmp"));

    const RadioState loaded = store.load(warning);
    CHECK(warning.empty() && loaded.volume == 77 && loaded.muted && !loaded.autoResume);
    CHECK(loaded.activeCountry == "BE");
    CHECK(loaded.presetOf("a") == 2 && loaded.presets[2]->genre == "JAZZ");
    CHECK(!loaded.presets[0] && loaded.lastStation && loaded.lastStation->name == "Nocturne Jazz");

    // Octets invalides venus de l'annuaire : l'enregistrement aboutit
    state.presets[2]->name = "Caf\xE9";
    CHECK(store.save(state));
    CHECK(store.load(warning).presetOf("a") == 2);

    CHECK(writeFileAtomic(file, "{ tronqu"));
    const RadioState broken = store.load(warning);
    CHECK(!warning.empty() && broken.volume == 50 && broken.presetOf("a") == -1);
    CHECK(fs::exists(directory / "etat.json.corrompu") && !fs::exists(file));

    CHECK(writeFileAtomic(file, R"({"version":1,"volume":500,"pays_actif":"nimporte","memoires":[1,{}]})"));
    const RadioState bounded = store.load(warning);
    CHECK(bounded.volume == 100 && bounded.activeCountry.empty() && !bounded.presets[1]);

    // Mémoires des versions précédentes : reprises du cache une seule fois, puis conservées
    // même si le cache est vidé
    const fs::path legacy = directory / "cache" / "webradio" / "etat.json";
    const fs::path settings = directory / "reglages" / "webradio" / "etat.json";
    CHECK(adoptStateFile(legacy, settings) == settings && !fs::exists(settings));
    CHECK(PresetStore(legacy).save(state));
    CHECK(adoptStateFile(legacy, settings) == settings);
    CHECK(PresetStore(settings).load(warning).presetOf("a") == 2);
    state.presets[2].reset();
    CHECK(PresetStore(legacy).save(state));
    CHECK(adoptStateFile(legacy, settings) == settings);
    fs::remove_all(directory / "cache");
    CHECK(PresetStore(settings).load(warning).presetOf("a") == 2);
    fs::remove_all(directory);

    // Réseau et qualité de réception (§3.7)
    CHECK(receptionQuality(false, 5, 1, 0) == 0);
    CHECK(receptionQuality(true, 2, 1, 0) > 0.999);
    CHECK(receptionQuality(true, 1, 0.5, 3) > 0.399 && receptionQuality(true, 1, 0.5, 3) < 0.401);
    CHECK(networkBars({LinkType::Offline, 90}, 1) == 0);
    CHECK(networkBars({LinkType::Ethernet, -1}, 0) == 4);
    CHECK(networkBars({LinkType::Wifi, 1}, 0) == 1);
    CHECK(networkBars({LinkType::Wifi, 76}, 0) == 4);
    CHECK(networkBars({LinkType::Wifi, -1}, 0.5) == 2);
    std::string name;
    CHECK(parseProcWireless("Inter-| sta-|   Quality\n face | tus | link level noise\n"
                            " wlan0: 0000   35.  -75.  -256\n", name) == 50);
    CHECK(name == "wlan0");
    CHECK(parseProcWireless("Inter-| sta-|\n face | tus |\n", name) == -1);
    const NetworkInfo here = queryNetwork();   // ne doit pas échouer
    CHECK(here.wifiPercent >= -1 && here.wifiPercent <= 100);

    return TEST_RESULT();
}
