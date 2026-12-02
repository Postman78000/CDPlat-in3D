// Lecture des étiquettes ReplayGain et gain appliqué (EF-PLY-08, EF-PLY-09)
#include "test_check.h"

#include "usb/audio/replay_gain.h"

#include <cmath>

using namespace cdpusb;

namespace {

bool near(float a, float b, float tolerance = 0.001f) { return std::fabs(a - b) <= tolerance; }

float decibels(float linear) { return 20.0f * std::log10(linear); }

void testTags() {
    const ReplayGainTags tags = readReplayGain({{"REPLAYGAIN_TRACK_GAIN", "-6.50 dB"},
                                                {"REPLAYGAIN_TRACK_PEAK", "0.988"},
                                                {"REPLAYGAIN_ALBUM_GAIN", "+2,25 dB"},
                                                {"REPLAYGAIN_ALBUM_PEAK", "1.02"}},
                                               false);
    CHECK(tags.trackGainDb && near(*tags.trackGainDb, -6.5f));
    CHECK(tags.albumGainDb && near(*tags.albumGainDb, 2.25f));
    CHECK(tags.trackPeak && near(*tags.trackPeak, 0.988f));
    CHECK(tags.albumPeak && near(*tags.albumPeak, 1.02f));
    // Étiquettes absurdes ou illisibles : ignorées
    const ReplayGainTags bad = readReplayGain({{"REPLAYGAIN_TRACK_GAIN", "fort"},
                                               {"REPLAYGAIN_ALBUM_GAIN", "900 dB"},
                                               {"REPLAYGAIN_TRACK_PEAK", "-1"}},
                                              false);
    CHECK(!bad.trackGainDb && !bad.albumGainDb && !bad.trackPeak);
    // Opus : Q7.8 aligné sur ReplayGain (+5 dB) ; ignoré pour un autre format
    const std::map<std::string, std::string> r128{{"R128_TRACK_GAIN", "-2816"},
                                                  {"R128_ALBUM_GAIN", "-1280"}};
    const ReplayGainTags opus = readReplayGain(r128, true);
    CHECK(opus.trackGainDb && near(*opus.trackGainDb, -6.0f));
    CHECK(opus.albumGainDb && near(*opus.albumGainDb, 0.0f));
    CHECK(!readReplayGain(r128, false).trackGainDb);
}

void testModes() {
    ReplayGainMode mode;
    CHECK(parseReplayGainMode("auto", mode) && mode == ReplayGainMode::Auto);
    CHECK(parseReplayGainMode("arret", mode) && mode == ReplayGainMode::Off);
    CHECK(!parseReplayGainMode("fort", mode));

    ReplayGainTags tags;
    tags.trackGainDb = -9.0f;
    tags.albumGainDb = -4.0f;
    tags.trackPeak = 0.5f;
    tags.albumPeak = 0.9f;
    ReplayGainSettings settings;
    const auto gain = [&](ReplayGainMode m, bool shuffled) {
        settings.mode = m;
        return decibels(replayGainFor(tags, settings, shuffled).linear);
    };
    CHECK(near(gain(ReplayGainMode::Track, false), -9.0f));
    CHECK(near(gain(ReplayGainMode::Album, true), -4.0f));
    CHECK(near(gain(ReplayGainMode::Auto, false), -4.0f));
    CHECK(near(gain(ReplayGainMode::Auto, true), -9.0f));
    CHECK(near(gain(ReplayGainMode::Off, true), 0.0f));

    // Pré-amplification, bornée à ±15 dB
    settings.preampDb = 3.0f;
    CHECK(near(gain(ReplayGainMode::Track, false), -6.0f));
    settings.preampDb = -40.0f;
    CHECK(near(gain(ReplayGainMode::Track, false), -24.0f));

    // Plafond : crête x gain <= 1
    settings.preampDb = 15.0f;
    settings.mode = ReplayGainMode::Track;
    tags.trackGainDb = 10.0f;
    AppliedGain applied = replayGainFor(tags, settings, false);
    CHECK(near(applied.linear * *tags.trackPeak, 1.0f) && !applied.limit);
    // Gain positif sans crête : écrêteur de sécurité
    tags.trackPeak.reset();
    applied = replayGainFor(tags, settings, false);
    CHECK(applied.limit && applied.linear > 1.0f);

    // Album demandé sans gain d'album : le gain de piste, et l'inverse
    ReplayGainTags onlyTrack;
    onlyTrack.trackGainDb = -7.0f;
    settings = {};
    settings.mode = ReplayGainMode::Album;
    CHECK(near(decibels(replayGainFor(onlyTrack, settings, false).linear), -7.0f));
    ReplayGainTags onlyAlbum;
    onlyAlbum.albumGainDb = -3.0f;
    settings.mode = ReplayGainMode::Track;
    CHECK(near(decibels(replayGainFor(onlyAlbum, settings, false).linear), -3.0f));

    // Sans étiquette : -6 dB par défaut, réglable ; rien à l'arrêt
    settings = {};
    CHECK(near(decibels(replayGainFor({}, settings, false).linear), -6.0f));
    settings.untaggedDb = -2.0f;
    CHECK(near(decibels(replayGainFor({}, settings, false).linear), -2.0f));
    settings.mode = ReplayGainMode::Off;
    CHECK(replayGainFor({}, settings, false).linear == 1.0f);
}

} // namespace

int main() {
    testTags();
    testModes();
    return TEST_RESULT();
}
