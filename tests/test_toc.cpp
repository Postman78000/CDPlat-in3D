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
    return TEST_RESULT();
}
