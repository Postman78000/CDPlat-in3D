#pragma once

// ReplayGain (EF-PLY-08 à 10) : lecture des étiquettes et gain à appliquer

#include <map>
#include <optional>
#include <string>

namespace cdpusb {

enum class ReplayGainMode { Auto, Track, Album, Off };

// « auto », « piste », « album » ou « arret »
bool parseReplayGainMode(const std::string& text, ReplayGainMode& out);

struct ReplayGainTags {
    std::optional<float> trackGainDb;
    std::optional<float> albumGainDb;
    std::optional<float> trackPeak;   // linéaire, 1 = pleine échelle
    std::optional<float> albumPeak;
};

// `tags` : étiquettes du fichier, clés en majuscules. `opus` : les valeurs
// R128 (Q7.8, référence -23 LUFS) sont alignées sur ReplayGain (+5 dB). Le gain
// d'en-tête Opus est appliqué par le décodeur et n'entre pas ici
ReplayGainTags readReplayGain(const std::map<std::string, std::string>& tags, bool opus);

struct ReplayGainSettings {
    static constexpr float kPreampLimitDb = 15.0f;
    static constexpr float kUntaggedGainDb = -6.0f;

    ReplayGainMode mode{ReplayGainMode::Auto};
    float preampDb{0.0f};
    float untaggedDb{kUntaggedGainDb};
};

struct AppliedGain {
    float linear{1.0f};
    bool limit{false};   // écrêteur de sécurité : gain positif sans crête connue
};

// `shuffledTracks` : lecture en aléatoire par pistes (mode Auto)
AppliedGain replayGainFor(const ReplayGainTags& tags, const ReplayGainSettings& settings,
                          bool shuffledTracks);

} // namespace cdpusb
