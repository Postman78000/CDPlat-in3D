// Annuaire : réponses JSON, filtrage, genres, bande, pays, cache et miroirs
#include "test_check.h"

#include "radio/files.h"
#include "radio/station_directory.h"

#include <chrono>
#include <filesystem>

using namespace webradio;
namespace fs = std::filesystem;

namespace {

nlohmann::json station(const std::string& uuid, const std::string& tags, int clicks,
                       const std::string& codec = "MP3", int ok = 1) {
    return {{"stationuuid", uuid}, {"name", "Station " + uuid}, {"url", "http://x/" + uuid},
            {"url_resolved", "http://y/" + uuid}, {"tags", tags}, {"codec", codec},
            {"bitrate", 128}, {"clickcount", clicks}, {"lastcheckok", ok}, {"hls", 0}};
}

class FakeHttp : public IHttpClient {
public:
    std::string body;
    std::string brokenServer;
    bool offline{false};
    std::vector<std::string> requests;

    bool get(const std::string& url, std::string& out, std::string& error, long, size_t) override {
        requests.push_back(url);
        if (offline || (!brokenServer.empty() && url.rfind(brokenServer, 0) == 0)) {
            error = "injoignable";
            return false;
        }
        out = body;
        return true;
    }
};

} // namespace

int main() {
    const EngineConfig config;
    {
        Station s = Station::fromJson(station("a", "Smooth, Jazz ,Pop", 3));
        CHECK(s.tagList().size() == 3);
        CHECK(genreOf(s, config) == "JAZZ");   // premier tag reconnu
        s.tags = "pop,jazz";
        CHECK(genreOf(s, config) == "POP");
        s.tags = "Actualit\xC3\xA9s";          // sans casse ni accent
        CHECK(genreOf(s, config) == "INFO");
        s.tags = "inconnu";
        CHECK(genreOf(s, config) == "MONDE");
        s.tags = "";
        CHECK(genreOf(s, config) == "MONDE");
        CHECK(s.playUrl() == "http://y/a");
        s.urlResolved.clear();
        CHECK(s.playUrl() == "http://x/a");
        CHECK(Station::fromJson(s.toJson()).uuid == "a");
        CHECK(!Station::fromJson(nlohmann::json::array()).valid());
        // Types inattendus ignorés sans exception
        CHECK(Station::fromJson({{"stationuuid", 5}, {"bitrate", "128"}}).bitrate == 128);
    }
    CHECK(isKnownCodec("mp3", false));
    CHECK(isKnownCodec("AAC+", false));
    CHECK(isKnownCodec("UNKNOWN", true));
    CHECK(!isKnownCodec("UNKNOWN", false));
    CHECK(!isKnownCodec("WMA", false));

    {   // Composition de la bande
        std::vector<Station> stations;
        const auto add = [&](const std::string& id, const std::string& tags, int clicks,
                             const std::string& codec = "MP3", int ok = 1) {
            stations.push_back(Station::fromJson(station(id, tags, clicks, codec, ok)));
        };
        for (int i = 0; i < 100; ++i) {
            add("pop" + std::to_string(i), "pop", 10000 - i);
        }
        for (int i = 0; i < 6; ++i) {
            add("jazz" + std::to_string(i), "jazz", 50 - i);
        }
        add("sport", "football", 1);
        add("morte", "rock", 99999, "MP3", 0);
        add("wma", "rock", 99999, "WMA");
        add("pop0", "pop", 5);   // doublon
        const Band band = composeBand("FR", stations, config);
        CHECK(band.size() == 64);
        CHECK(band.zones.size() == 3);   // JAZZ, POP, SPORT : ordre du cadran
        CHECK(band.zones[0].genre == "JAZZ" && band.zones[0].first == 0);
        CHECK(band.zones[0].count == 4);   // quatre places réservées
        CHECK(band.zones[1].genre == "POP" && band.zones[1].count == 59);
        CHECK(band.zones[2].genre == "SPORT" && band.zones[2].first == 63);
        CHECK(band.stations[0].uuid == "jazz0" && band.stations[3].uuid == "jazz3");
        CHECK(band.stations[4].uuid == "pop0" && band.stations[4].genre == "POP");
        CHECK(band.indexOf("sport") == 63 && band.indexOf("morte") == -1);
        EngineConfig small = config;
        small.bandStations = 3;
        CHECK(composeBand("FR", stations, small).size() == 3);
        CHECK(composeBand("FR", {}, config).empty());
    }

    {   // Ordre des pays
        const std::vector<Country> ordered = orderCountries(
            {{"EG", "Egypt", 3}, {"EC", "Ecuador", 2}, {"DE", "Germany", 5}, {"US", "USA", 9},
             {"FR", "France", 7}, {"ES", "Spain", 1}, {"ZZ", "Nulle part", 0},
             {"x", "invalide", 4}});
        CHECK(ordered.size() == 7);
        CHECK(ordered[0].code == "FR" && ordered[0].stationCount == 7);
        CHECK(ordered[1].code == "US" && ordered[1].name == "\xC3\x89tats-Unis");
        CHECK(ordered[2].code == "GB" && ordered[2].stationCount == 0);
        // Allemagne, Égypte, Équateur, Espagne : sans tenir compte des accents
        CHECK(ordered[3].code == "DE");
        CHECK(ordered[4].code == "EG");
        CHECK(ordered[5].code == "EC");
        CHECK(ordered[6].code == "ES");
        CHECK(frenchCountryName("BE") == "Belgique");
        CHECK(knownCountries().size() > 240);
    }

    {   // Cache, miroirs et fonctionnement hors ligne
        const fs::path directory = fs::temp_directory_path() / "cdplat-test-annuaire";
        fs::remove_all(directory);
        FakeHttp http;
        http.brokenServer = "https://un";
        http.body = nlohmann::json::array({station("a", "jazz", 1)}).dump();
        StationDirectory stations(http, directory, config,
                                  [] { return std::vector<std::string>{"https://un", "https://deux"}; });
        std::vector<Station> out;
        std::string error;
        CHECK(stations.stations("FR", out, error) == Source::Network);
        CHECK(out.size() == 1 && http.requests.size() == 2);
        CHECK(http.requests[1] ==
              "https://deux/json/stations/search?countrycode=FR&hidebroken=true"
              "&order=clickcount&reverse=true&limit=500");
        CHECK(stations.stations("FR", out, error) == Source::Cache);
        CHECK(http.requests.size() == 2);   // aucune requête

        // Cache expiré : le réseau est consulté, puis le cache sert hors ligne
        fs::last_write_time(directory / "stations_FR.json",
                            fs::file_time_type::clock::now() - std::chrono::hours(25));
        http.offline = true;
        CHECK(stations.stations("FR", out, error) == Source::StaleCache);
        CHECK(out.size() == 1);
        CHECK(stations.stations("BE", out, error) == Source::None);
        CHECK(out.empty() && !error.empty());
        CHECK(stations.stations("../x", out, error) == Source::None);

        http.offline = false;
        Station refreshed;
        CHECK(stations.refresh("ab-12", refreshed, error));
        CHECK(refreshed.genre == "JAZZ");
        const size_t before = http.requests.size();
        CHECK(!stations.refresh("x&y=1", refreshed, error));
        stations.countClick("ab-12");   // désactivé par défaut
        CHECK(http.requests.size() == before);

        // Réponse inexploitable : le cache n'est pas écrasé
        http.body = "<html>";
        fs::last_write_time(directory / "stations_FR.json",
                            fs::file_time_type::clock::now() - std::chrono::hours(25));
        CHECK(stations.stations("FR", out, error) == Source::StaleCache);
        CHECK(out.size() == 1);

        http.body = R"([{"iso_3166_1":"FR","name":"France","stationcount":12},{"name":"?"}])";
        std::vector<Country> countries;
        CHECK(stations.countries(countries, error) == Source::Network);
        CHECK(countries.size() == 1 && countries[0].stationCount == 12);
        fs::remove_all(directory);
    }

    {   // Configuration et choix d'installation
        EngineConfig custom;
        std::string error;
        CHECK(parseEngineConfig(
            R"({"bande":{"stations":9999,"places_par_genre":2},"audio":{"tampon_capacite_s":4,"tampon_demarrage_s":30},"genres":[{"nom":"TEST","tags":["x"]}]})",
            custom, error));
        CHECK(custom.bandStations == 500 && custom.placesPerGenre == 2);
        CHECK(custom.bufferCapacityS == 4 && custom.bufferStartS == 4);
        CHECK(custom.genres.size() == 1);
        CHECK(!parseEngineConfig("{", custom, error));

        const InstallChoices choices = parseInstallChoices(
            "\xEF\xBB\xBF" "facade=3\r\nfinition=Noir\npays=be\n# commentaire\n"
            "decodeurs_aac=ffmpeg, mediafoundation\nffmpeg_aac_dossier=C:\\ff\\bin\n");
        CHECK(choices.facade == 3 && choices.finish == "noir" && choices.country == "BE");
        CHECK(choices.aacDecoders.size() == 2 && choices.aacDecoders[1] == "mediafoundation");
        CHECK(choices.ffmpegAacDir == "C:\\ff\\bin");
        const InstallChoices invalid = parseInstallChoices("facade=7\nfinition=or\npays=FRA\n");
        CHECK(invalid.facade == 1 && invalid.finish == "champagne" && invalid.country == "FR");
    }

    return TEST_RESULT();
}
