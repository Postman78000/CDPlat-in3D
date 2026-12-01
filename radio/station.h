#pragma once

// Station de l'annuaire Radio Browser (champs conservés, cahier des charges §3.1)

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace webradio {

struct Station {
    std::string uuid;
    std::string name;
    std::string url;
    std::string urlResolved;
    std::string favicon;
    std::string tags;          // liste séparée par des virgules
    std::string countryCode;
    std::string codec;         // MP3, AAC, AAC+, OGG, OPUS, FLAC...
    int bitrate{0};            // kbit/s ; 0 : inconnu
    bool hls{false};
    bool lastCheckOk{true};
    long long clickCount{0};
    std::string genre;         // calculé (§3.2), conservé avec les mémoires

    bool valid() const { return !uuid.empty() && !playUrl().empty(); }
    const std::string& playUrl() const { return urlResolved.empty() ? url : urlResolved; }
    std::vector<std::string> tagList() const;

    nlohmann::json toJson() const;
    // Accepte la réponse de l'annuaire comme le format conservé sur disque
    static Station fromJson(const nlohmann::json& value);
};

} // namespace webradio
