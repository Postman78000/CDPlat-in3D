#include "../src/CdDiscStore.hpp"
#include "../src/MusicBrainzClient.hpp"
#include "user_db.h"
#include "platform_env.h"
#include "platform_paths.h"
#include "test_check.h"

#include <cstdio>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

int main() {
    std::ifstream in(CDP_TEST_FIXTURE, std::ios::binary);
    CHECK(in.is_open());
    std::ostringstream content;
    content << in.rdbuf();

    const std::string discId = "JfiJMdwq9Wb0gtPvOzCo5CtmV7U-";
    MusicBrainzDiscInfo info;
    CHECK(MusicBrainzClient::parseResponse(content.str(), discId, info));
    CHECK(info.found);
    CHECK(info.discId == discId);
    CHECK(info.releaseId == "96b57c58-961b-35ec-8ec4-244c9e166cdd");
    CHECK(info.album == "So");
    CHECK(info.artist == "Peter Gabriel");
    CHECK(info.trackTitles.size() == 9);

    // Nouvelles tentatives : seulement après un échec passager
    {
        const std::vector<std::chrono::milliseconds> delays(3, std::chrono::milliseconds(1));
        int calls = 0;
        const auto run = [&delays, &calls](const std::vector<long>& statuses,
                                           const std::atomic<bool>* cancel) {
            calls = 0;
            std::string body;
            const bool ok = MusicBrainzClient::fetchWithRetry(
                [&calls, &statuses](std::string& response) -> long {
                    response += "x";
                    const size_t index = static_cast<size_t>(calls++);
                    return index < statuses.size() ? statuses[index] : statuses.back();
                },
                delays, body, cancel);
            // Le corps d'un échec précédent ne doit pas s'accumuler
            return ok && body == "x";
        };
        CHECK(run({200}, nullptr) && calls == 1);
        CHECK(run({503, 0, 429, 200}, nullptr) && calls == 4);
        CHECK(!run({503}, nullptr) && calls == 4);
        CHECK(!run({404, 200}, nullptr) && calls == 1);
        CHECK(!run({400, 200}, nullptr) && calls == 1);
        const std::atomic<bool> cancelled{true};
        CHECK(!run({200}, &cancelled) && calls == 0);

        // Recherche persistante : le dernier délai se répète jusqu'à la réponse
        std::string body;
        std::vector<bool> retries;
        const auto note = [&retries](long, bool willRetry) { retries.push_back(willRetry); };
        int attempts = 0;
        CHECK(MusicBrainzClient::fetchWithRetry(
            [&attempts](std::string&) -> long { return ++attempts < 12 ? 503 : 200; },
            delays, body, nullptr, true, note));
        CHECK(attempts == 12 && retries == std::vector<bool>(11, true));

        // Un refus définitif l'arrête aussi
        retries.clear();
        CHECK(!MusicBrainzClient::fetchWithRetry(
            [](std::string&) -> long { return 404; }, delays, body, nullptr, true, note));
        CHECK(retries == std::vector<bool>{false});

        // Et l'annulation (éjection) interrompt la boucle
        std::atomic<bool> stop{false};
        attempts = 0;
        CHECK(!MusicBrainzClient::fetchWithRetry(
            [&attempts, &stop](std::string&) -> long {
                if (++attempts == 7) {
                    stop = true;
                }
                return 0;
            },
            delays, body, &stop, true));
        CHECK(attempts == 7);
    }

    MusicBrainzDiscInfo other;
    CHECK(!MusicBrainzClient::parseResponse("pas du JSON", discId, other));
    CHECK(!MusicBrainzClient::parseResponse("{\"releases\":[]}", discId, other));
    CHECK(!MusicBrainzClient::parseResponse("{\"releases\":[{}]}", discId, other));
    // Types inattendus : pas d'exception
    CHECK(!MusicBrainzClient::parseResponse(
        "{\"releases\":[{\"title\":null,\"media\":[1,2],\"artist-credit\":[3]}]}", discId, other));
    CHECK(!other.found);

    // Cache permanent : base unique de l'utilisateur, dans un dossier de données isolé (issue #26)
    const fs::path root = fs::temp_directory_path() / "cdp_test_mb";
    fs::remove_all(root);
    fs::create_directories(root / "ancien");
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", "");
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", cdp::pathToUtf8(root / "data").c_str());

    info.album = "Titre \"cit\xC3\xA9\"";
    MusicBrainzClient::saveToCache(info);
    MusicBrainzDiscInfo cached;
    CHECK(MusicBrainzClient::loadFromCache(discId, cached));
    CHECK(cached.album == info.album && cached.artist == info.artist);
    CHECK(cached.releaseId == info.releaseId);
    CHECK(cached.trackTitles == info.trackTitles);
    CHECK(fs::exists(root / "data" / "cdplat.db"));
    CHECK(!MusicBrainzClient::loadFromCache("absent", cached));
    // Un disque réécrit remplace le précédent, ses pistes aussi
    info.trackTitles.resize(2);
    info.album = "Autre titre";
    MusicBrainzClient::saveToCache(info);
    CHECK(MusicBrainzClient::loadFromCache(discId, cached));
    CHECK(cached.album == "Autre titre" && cached.trackTitles.size() == 2);

    // Fichiers écrits par la version précédente : importés une fois, laissés en place
    std::ofstream(root / "ancien" / "musicbrainz_ancien.json")
        << "{\"discid\":\"ancien\",\"musicbrainzid\":\"ancien\",\"releaseid\":\"r1\","
           "\"artist\":\"A\",\"album\":\"B\",\"tracks\":[\"un\",\"deux\"]}";
    std::ofstream(root / "ancien" / "musicbrainz_casse.json") << "pas du json";
    std::ofstream(root / "ancien" / "musicbrainz_vide.json") << "{\"artist\":\"\"}";
    std::ofstream(root / "ancien" / "autre.json") << "{}";
    std::string error;
    auto db = cdp::UserDb::open(root / "data" / "cdplat.db", error);
    CHECK(db != nullptr);
    CHECK(cdp::CdDiscStore::importLegacy(*db, root / "ancien") == 1);
    CHECK(cdp::CdDiscStore::importLegacy(*db, root / "ancien") == 0);            // sans doublon
    CHECK(cdp::CdDiscStore::importLegacy(*db, root / "absent") == 0);
    db.reset();
    CHECK(MusicBrainzClient::loadFromCache("ancien", cached));
    CHECK(cached.releaseId == "r1" && cached.trackTitles.size() == 2 && cached.artist == "A");
    CHECK(fs::exists(root / "ancien" / "musicbrainz_ancien.json"));
    // Un disque déjà connu n'est pas écrasé par l'import
    std::ofstream(root / "ancien" / ("musicbrainz_" + discId + ".json"))
        << "{\"artist\":\"X\",\"album\":\"Ancien\",\"tracks\":[\"a\"]}";
    db = cdp::UserDb::open(root / "data" / "cdplat.db", error);
    CHECK(cdp::CdDiscStore::importLegacy(*db, root / "ancien") == 0);
    db.reset();
    CHECK(MusicBrainzClient::loadFromCache(discId, cached) && cached.album == "Autre titre");
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", "");
    cdp::CdDiscStore::close();                                                    // Windows : base ouverte
    fs::remove_all(root);

    // Requête réelle, hors de la suite par défaut : CDP_TEST_NETWORK=1
    if (std::getenv("CDP_TEST_NETWORK")) {
        MusicBrainzClient client;
        const MusicBrainzDiscInfo online = client.queryDiscInfo(discId);
        CHECK(online.found);
        CHECK(!online.releaseId.empty() && !online.trackTitles.empty());
        std::printf("reseau : %s - %s (%zu pistes)\n", online.artist.c_str(),
                    online.album.c_str(), online.trackTitles.size());
    }

    return TEST_RESULT();
}
