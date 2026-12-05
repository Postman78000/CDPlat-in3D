#include "band.h"

#include "text.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace webradio {

std::string genreOf(const Station& station, const EngineConfig& config) {
    for (const std::string& tag : station.tagList()) {
        const std::string folded = foldForSort(tag);
        for (const GenreRule& rule : config.genres) {
            for (const std::string& known : rule.tags) {
                if (folded == foldForSort(known)) {
                    return rule.name;
                }
            }
        }
    }
    return config.fallbackGenre;
}

bool isKnownCodec(const std::string& codec, bool hls) {
    std::string upper;
    for (const char c : codec) {
        upper += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    static const char* const kKnown[] = {"MP3", "AAC", "AAC+", "OGG", "OPUS", "FLAC", "HLS"};
    for (const char* name : kKnown) {
        if (upper == name) {
            return true;
        }
    }
    // HLS : le codec annoncé est souvent inconnu ou composé (« AAC,H.264 »)
    return hls && (upper.empty() || upper == "UNKNOWN");
}

int Band::indexOf(const std::string& uuid) const {
    for (size_t i = 0; i < stations.size(); ++i) {
        if (stations[i].uuid == uuid) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

Band composeBand(const std::string& country, const std::vector<Station>& stations,
                 const EngineConfig& config) {
    std::vector<Station> candidates;
    std::set<std::string> seen;
    for (Station station : stations) {
        if (!station.valid() || station.name.empty() || !station.lastCheckOk ||
            !isKnownCodec(station.codec, station.hls) || !seen.insert(station.uuid).second) {
            continue;
        }
        station.genre = genreOf(station, config);
        candidates.push_back(std::move(station));
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Station& a, const Station& b) { return a.clickCount > b.clickCount; });

    const size_t capacity = static_cast<size_t>(std::max(1, config.bandStations));
    std::vector<bool> chosen(candidates.size(), false);
    size_t count = 0;
    // D'abord les places réservées à chaque genre, dans l'ordre du cadran
    for (const GenreRule& rule : config.genres) {
        int places = config.placesPerGenre;
        for (size_t i = 0; i < candidates.size() && places > 0 && count < capacity; ++i) {
            if (!chosen[i] && candidates[i].genre == rule.name) {
                chosen[i] = true;
                ++count;
                --places;
            }
        }
    }
    for (size_t i = 0; i < candidates.size() && count < capacity; ++i) {
        if (!chosen[i]) {
            chosen[i] = true;
            ++count;
        }
    }

    Band band;
    band.country = country;
    std::vector<std::string> order;
    for (const GenreRule& rule : config.genres) {
        order.push_back(rule.name);
    }
    if (std::find(order.begin(), order.end(), config.fallbackGenre) == order.end()) {
        order.push_back(config.fallbackGenre);
    }
    for (const std::string& genre : order) {
        const int first = band.size();
        for (size_t i = 0; i < candidates.size(); ++i) {
            if (chosen[i] && candidates[i].genre == genre) {
                band.stations.push_back(candidates[i]);
            }
        }
        if (band.size() > first) {
            band.zones.push_back({genre, first, band.size() - first});
        }
    }
    return band;
}

std::string searchKey(const std::string& name) {
    const std::string folded = foldForSort(name);
    size_t start = 0;
    while (start < folded.size() && !std::isalnum(static_cast<unsigned char>(folded[start]))) {
        ++start;
    }
    return folded.substr(start);
}

std::vector<Station> composeFullList(const std::vector<Station>& stations,
                                     const EngineConfig& config) {
    std::vector<Station> out;
    std::set<std::string> seen;
    for (Station station : stations) {
        if (!station.valid() || station.name.empty() || !station.lastCheckOk ||
            !isKnownCodec(station.codec, station.hls) || !seen.insert(station.uuid).second) {
            continue;
        }
        station.genre = genreOf(station, config);
        out.push_back(std::move(station));
    }
    std::stable_sort(out.begin(), out.end(), [](const Station& a, const Station& b) {
        return searchKey(a.name) < searchKey(b.name);
    });
    return out;
}

std::string frenchCountryName(const std::string& code) {
    for (const Country& country : knownCountries()) {
        if (country.code == code) {
            return country.name;
        }
    }
    return {};
}

std::vector<Country> orderCountries(const std::vector<Country>& countries) {
    static const char* const kFirst[] = {"FR", "US", "GB"};
    std::vector<Country> head;
    for (const char* code : kFirst) {
        Country entry{code, frenchCountryName(code), 0};
        for (const Country& country : countries) {
            if (country.code == code) {
                entry.stationCount += country.stationCount;
            }
        }
        head.push_back(entry);
    }
    std::vector<Country> others;
    for (Country country : countries) {
        if (!isCountryCode(country.code) || country.stationCount <= 0 || country.code == "FR" ||
            country.code == "US" || country.code == "GB") {
            continue;
        }
        const std::string french = frenchCountryName(country.code);
        if (!french.empty()) {
            country.name = french;
        } else if (country.name.empty()) {
            country.name = country.code;
        }
        const auto same = std::find_if(others.begin(), others.end(), [&](const Country& o) {
            return o.code == country.code;
        });
        if (same != others.end()) {
            same->stationCount += country.stationCount;
        } else {
            others.push_back(std::move(country));
        }
    }
    std::sort(others.begin(), others.end(), [](const Country& a, const Country& b) {
        return foldForSort(a.name) < foldForSort(b.name);
    });
    head.insert(head.end(), others.begin(), others.end());
    return head;
}

} // namespace webradio
