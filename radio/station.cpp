#include "station.h"

#include "text.h"

#include <cstdlib>

namespace webradio {

namespace {

// L'annuaire ne garantit pas les types : toute valeur inattendue est ignorée
std::string str(const nlohmann::json& v, const char* key) {
    const auto it = v.find(key);
    return it != v.end() && it->is_string() ? it->get<std::string>() : std::string();
}

long long integer(const nlohmann::json& v, const char* key, long long fallback = 0) {
    const auto it = v.find(key);
    if (it == v.end()) {
        return fallback;
    }
    if (it->is_number()) {
        return it->get<long long>();
    }
    if (it->is_boolean()) {
        return it->get<bool>() ? 1 : 0;
    }
    return it->is_string() ? std::atoll(it->get<std::string>().c_str()) : fallback;
}

} // namespace

std::vector<std::string> Station::tagList() const {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= tags.size()) {
        size_t end = tags.find(',', start);
        if (end == std::string::npos) {
            end = tags.size();
        }
        const std::string tag = trim(tags.substr(start, end - start));
        if (!tag.empty()) {
            out.push_back(tag);
        }
        start = end + 1;
    }
    return out;
}

nlohmann::json Station::toJson() const {
    return {{"stationuuid", uuid},   {"name", name},
            {"url", url},            {"url_resolved", urlResolved},
            {"favicon", favicon},    {"tags", tags},
            {"countrycode", countryCode}, {"codec", codec},
            {"bitrate", bitrate},    {"hls", hls ? 1 : 0},
            {"lastcheckok", lastCheckOk ? 1 : 0}, {"clickcount", clickCount},
            {"genre", genre}};
}

Station Station::fromJson(const nlohmann::json& v) {
    Station s;
    if (!v.is_object()) {
        return s;
    }
    s.uuid = str(v, "stationuuid");
    s.name = trim(str(v, "name"));
    s.url = str(v, "url");
    s.urlResolved = str(v, "url_resolved");
    s.favicon = str(v, "favicon");
    s.tags = str(v, "tags");
    s.countryCode = str(v, "countrycode");
    s.codec = str(v, "codec");
    s.bitrate = static_cast<int>(integer(v, "bitrate"));
    s.hls = integer(v, "hls") != 0;
    s.lastCheckOk = integer(v, "lastcheckok", 1) != 0;
    s.clickCount = integer(v, "clickcount");
    s.genre = str(v, "genre");
    return s;
}

} // namespace webradio
