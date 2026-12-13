// État persistant du tuner : mémoires, fichier corrompu, qualité de réception
#include "test_check.h"

#include "radio/files.h"
#include "radio/network_status.h"
#include "radio/preset_store.h"
#include "radio/radio_setup.h"

#include <filesystem>

using namespace webradio;
namespace fs = std::filesystem;

namespace {

const char* const kLegacyState = R"({"version":1,"volume":64,"muet":true,"pays_actif":"BE","reprise_auto":false,
  "derniere_station":{"stationuuid":"b","name":"Radio B","url":"http://exemple/b"},
  "memoires":[null,{"stationuuid":"a","name":"Nocturne Jazz","url":"http://exemple/flux","tags":"jazz"},null]})";

}

int main() {
    // État de la base unique : mémoires, dernière station, volume (issue #26)
    const fs::path directory = fs::temp_directory_path() / "cdplat-test-memoires";
    fs::remove_all(directory);
    fs::create_directories(directory);
    const fs::path db = directory / "cdplat.db";
    const PresetStore store(db);
    std::string warning;

    RadioState state = store.load(warning);
    CHECK(warning.empty() && state.volume == 50 && !state.muted && state.autoResume);
    CHECK(!state.lastStation && state.presetOf("a") == -1);

    Station station;
    station.uuid = "a";
    station.name = "Nocturne Jazz";
    station.url = "http://exemple/flux";
    station.genre = "JAZZ";
    station.bitrate = 128;
    station.hls = true;
    station.lastCheckOk = false;
    station.clickCount = 12345678901LL;
    state.presets[2] = station;
    state.lastStation = station;
    state.volume = 77;
    state.muted = true;
    state.activeCountry = "BE";
    state.autoResume = false;
    CHECK(store.save(state));
    CHECK(fs::exists(db));

    const RadioState loaded = store.load(warning);
    CHECK(warning.empty() && loaded.volume == 77 && loaded.muted && !loaded.autoResume);
    CHECK(loaded.activeCountry == "BE");
    CHECK(loaded.presetOf("a") == 2 && loaded.presets[2]->genre == "JAZZ");
    CHECK(loaded.presets[2]->bitrate == 128 && loaded.presets[2]->hls && !loaded.presets[2]->lastCheckOk);
    CHECK(loaded.presets[2]->clickCount == 12345678901LL);
    CHECK(!loaded.presets[0] && loaded.lastStation && loaded.lastStation->name == "Nocturne Jazz");

    // Les données survivent à la fermeture, et un autre appareil du même processus les voit
    store.close();
    CHECK(store.load(warning).presetOf("a") == 2);
    {
        const PresetStore other(db);
        CHECK(other.load(warning).volume == 77);
    }

    // Octets invalides venus de l'annuaire : l'enregistrement aboutit
    state.presets[2]->name = "Caf\xE9";
    CHECK(store.save(state));
    CHECK(store.load(warning).presetOf("a") == 2);

    // Une mémoire libérée disparaît, la station qui n'est plus nulle part aussi
    state.presets[2].reset();
    state.lastStation.reset();
    CHECK(store.save(state));
    const RadioState emptied = store.load(warning);
    CHECK(emptied.presetOf("a") == -1 && !emptied.lastStation && emptied.volume == 77);

    // Base illisible : mise de côté et recréée, valeurs par défaut, avertissement
    store.close();
    CHECK(writeFileAtomic(db, std::string(4096, 'x')));
    const RadioState broken = store.load(warning);
    CHECK(!warning.empty() && broken.volume == 50 && broken.presetOf("a") == -1);
    CHECK(fs::exists(fs::path(db.string() + ".corrompue")));
    CHECK(store.save(state) && store.load(warning).volume == 77);
    store.close();

    // Ancien etat.json : importé une fois, laissé en place, jamais relu ensuite
    const fs::path legacy = directory / "ancien" / "etat.json";
    CHECK(writeFileAtomic(legacy, kLegacyState));
    const fs::path importedDb = directory / "import" / "cdplat.db";
    {
        const PresetStore imported(importedDb, legacy);
        const RadioState read = imported.load(warning);
        CHECK(warning.empty() && read.volume == 64 && read.muted && !read.autoResume);
        CHECK(read.activeCountry == "BE" && read.presetOf("a") == 1 && read.presets[1]->tags == "jazz");
        CHECK(read.lastStation && read.lastStation->uuid == "b");
        RadioState changed = read;
        changed.volume = 20;
        CHECK(imported.save(changed));
    }
    CHECK(fs::exists(legacy));
    CHECK(writeFileAtomic(legacy, R"({"version":1,"volume":99})"));
    {
        const PresetStore again(importedDb, legacy);
        const RadioState read = again.load(warning);
        CHECK(read.volume == 20 && read.presetOf("a") == 1);       // le fichier n'est pas réimporté
    }
    // Valeurs hors limites et mémoires invalides de l'ancien fichier
    CHECK(writeFileAtomic(legacy, R"({"version":1,"volume":500,"pays_actif":"nimporte","memoires":[1,{}]})"));
    {
        const PresetStore bounded(directory / "bornes" / "cdplat.db", legacy);
        const RadioState read = bounded.load(warning);
        CHECK(read.volume == 100 && read.activeCountry.empty() && !read.presets[1]);
    }
    // Ancien fichier illisible : valeurs par défaut, avertissement, fichier conservé
    CHECK(writeFileAtomic(legacy, "{ tronqu"));
    {
        const PresetStore damaged(directory / "casse" / "cdplat.db", legacy);
        const RadioState read = damaged.load(warning);
        CHECK(!warning.empty() && read.volume == 50 && fs::exists(legacy));
        CHECK(damaged.save(read) && damaged.load(warning).volume == 50);
    }

    // Mémoires des versions précédentes : reprises du cache une seule fois, puis conservées
    // même si le cache est vidé
    const fs::path oldCache = directory / "cache" / "webradio" / "etat.json";
    const fs::path settings = directory / "reglages" / "webradio" / "etat.json";
    CHECK(adoptStateFile(oldCache, settings) == settings && !fs::exists(settings));
    CHECK(writeFileAtomic(oldCache, kLegacyState));
    CHECK(adoptStateFile(oldCache, settings) == settings);
    CHECK(fs::exists(settings));
    CHECK(writeFileAtomic(oldCache, R"({"version":1,"volume":1})"));
    CHECK(adoptStateFile(oldCache, settings) == settings);
    fs::remove_all(directory / "cache");
    std::string kept;
    CHECK(readFile(settings, kept) && kept.find("\"volume\":64") != std::string::npos);
    PresetStore("", settings);                                   // jamais ouvert : aucune base créée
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
