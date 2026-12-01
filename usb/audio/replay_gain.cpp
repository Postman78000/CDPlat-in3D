#include "replay_gain.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace cdpusb {

namespace {

// Nombre en tête du texte (« -6.20 dB »), avec le point décimal quelle que soit
// la langue du système ; la virgule est tolérée
std::optional<float> number(const std::map<std::string, std::string>& tags, const char* key) {
    const auto it = tags.find(key);
    if (it == tags.end()) {
        return std::nullopt;
    }
    std::string text = it->second;
    std::replace(text.begin(), text.end(), ',', '.');
    std::istringstream in(text);
    in.imbue(std::locale::classic());
    float value = 0;
    if (!(in >> value) || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

std::optional<float> gain(const std::map<std::string, std::string>& tags, const char* key) {
    const std::optional<float> value = number(tags, key);
    // Une valeur aberrante est une étiquette fausse
    return value && std::fabs(*value) <= 60.0f ? value : std::nullopt;
}

std::optional<float> peak(const std::map<std::string, std::string>& tags, const char* key) {
    const std::optional<float> value = number(tags, key);
    return value && *value > 0.0f && *value <= 16.0f ? value : std::nullopt;
}

std::optional<float> r128(const std::map<std::string, std::string>& tags, const char* key) {
    const std::optional<float> value = number(tags, key);
    if (!value || *value < -32768.0f || *value > 32767.0f) {
        return std::nullopt;
    }
    return *value / 256.0f + 5.0f;
}

} // namespace

bool parseReplayGainMode(const std::string& text, ReplayGainMode& out) {
    if (text == "auto") {
        out = ReplayGainMode::Auto;
    } else if (text == "piste") {
        out = ReplayGainMode::Track;
    } else if (text == "album") {
        out = ReplayGainMode::Album;
    } else if (text == "arret") {
        out = ReplayGainMode::Off;
    } else {
        return false;
    }
    return true;
}

ReplayGainTags readReplayGain(const std::map<std::string, std::string>& tags, bool opus) {
    ReplayGainTags out;
    out.trackGainDb = gain(tags, "REPLAYGAIN_TRACK_GAIN");
    out.albumGainDb = gain(tags, "REPLAYGAIN_ALBUM_GAIN");
    out.trackPeak = peak(tags, "REPLAYGAIN_TRACK_PEAK");
    out.albumPeak = peak(tags, "REPLAYGAIN_ALBUM_PEAK");
    if (opus) {
        if (const std::optional<float> track = r128(tags, "R128_TRACK_GAIN")) {
            out.trackGainDb = track;
        }
        if (const std::optional<float> album = r128(tags, "R128_ALBUM_GAIN")) {
            out.albumGainDb = album;
        }
    }
    return out;
}

AppliedGain replayGainFor(const ReplayGainTags& tags, const ReplayGainSettings& settings,
                          bool shuffledTracks) {
    if (settings.mode == ReplayGainMode::Off) {
        return {};
    }
    const bool album = settings.mode == ReplayGainMode::Album ||
                       (settings.mode == ReplayGainMode::Auto && !shuffledTracks);
    // Le gain voulu, sinon l'autre ; la crête suit le gain retenu
    const bool useAlbum = album ? tags.albumGainDb.has_value()
                                : !tags.trackGainDb && tags.albumGainDb;
    const std::optional<float> db = useAlbum ? tags.albumGainDb : tags.trackGainDb;
    const std::optional<float> top = useAlbum ? tags.albumPeak : tags.trackPeak;
    const float limit = ReplayGainSettings::kPreampLimitDb;
    const float total = db ? *db + std::clamp(settings.preampDb, -limit, limit)
                           : settings.untaggedDb;
    AppliedGain out;
    out.linear = std::pow(10.0f, total / 20.0f);
    if (db && top) {
        out.linear = std::min(out.linear, 1.0f / *top);
    } else {
        out.limit = out.linear > 1.0f;
    }
    return out;
}

} // namespace cdpusb
