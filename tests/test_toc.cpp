#include "../src/CDToc.hpp"
#include "test_check.h"

int main() {
    Toc toc;
    toc.first = 1;
    toc.last = 3;
    toc.tracks = {{1, 0, 7499, true}, {2, 7500, 12074, true}, {3, 12075, 12148, true}};
    toc.leadout = 12149;

    const std::vector<int> durations = cd_toc::trackDurations(toc);
    CHECK(durations == (std::vector<int>{100, 61, 0}));

    // somme des débuts (0 + 100 + 161) % 256 = 261 -> octet de poids fort 0x05
    // (débordement conservé), durée totale 161 s = 0xa1, 3 pistes
    CHECK(cd_toc::cddbDiscId(toc) == "0500a103");

    const MusicBrainzToc mb = cd_toc::musicBrainzToc(toc);
    CHECK(mb.firstTrack == 1 && mb.lastTrack == 3);
    CHECK(mb.offsets == (std::vector<int>{150, 7650, 12225}));
    CHECK(mb.leadoutOffset == 12299);

    CHECK(cd_toc::trackDurations(Toc{}).empty());
    CHECK(cd_toc::cddbDiscId(Toc{}).empty());
    CHECK(cd_toc::musicBrainzToc(Toc{}).offsets.empty());
    // CD enrichi : la piste de données n'est pas lue, l'écart de session est retiré
    Toc mixed;
    mixed.tracks = {{1, 0, 19999, true}, {2, 20000, 59999, true}, {3, 60000, 69999, false}};
    const std::vector<TocTrack> audio = cd_toc::audioTracks(mixed);
    CHECK(audio.size() == 2);
    CHECK(audio[1].number == 2 && audio[1].lastLsn == 60000 - 11400 - 1);
    // Piste de données en tête : les pistes audio sont renumérotées à partir de 1
    mixed.tracks = {{1, 0, 999, false}, {2, 1000, 1999, true}};
    CHECK(cd_toc::audioTracks(mixed).size() == 1);
    CHECK(cd_toc::audioTracks(mixed)[0].number == 1 && cd_toc::audioTracks(mixed)[0].firstLsn == 1000);

    return TEST_RESULT();
}
