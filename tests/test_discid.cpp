// La fixture est une réponse /ws/2/discid : sa racine porte l'identifiant
// attendu et la table des matières du disque
#include "../src/MusicBrainzClient.hpp"
#include "test_check.h"

#include <nlohmann/json.hpp>

#include <fstream>

int main() {
    std::ifstream in(CDP_TEST_FIXTURE, std::ios::binary);
    CHECK(in.is_open());
    const nlohmann::json fixture = nlohmann::json::parse(in, nullptr, false);
    CHECK(!fixture.is_discarded());
    if (g_testFailures != 0) {
        return TEST_RESULT();
    }

    MusicBrainzToc toc;
    toc.firstTrack = 1;
    toc.lastTrack = fixture.at("offset-count").get<int>();
    toc.offsets = fixture.at("offsets").get<std::vector<int>>();
    toc.leadoutOffset = fixture.at("sectors").get<int>();
    const std::string expected = fixture.at("id").get<std::string>();

    CHECK(expected == "JfiJMdwq9Wb0gtPvOzCo5CtmV7U-");
    CHECK(MusicBrainzClient::calculateDiscIdInternal(toc) == expected);
    CHECK(MusicBrainzClient::calculateDiscId(toc) == expected);  // libdiscid si active

    // TOC incohérente : pas d'identifiant
    toc.offsets.pop_back();
    CHECK(MusicBrainzClient::calculateDiscIdInternal(toc).empty());
    CHECK(MusicBrainzClient::calculateDiscId(MusicBrainzToc{}).empty());
    return TEST_RESULT();
}
