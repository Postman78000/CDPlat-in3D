#include "config.h"

#include "text.h"
#include "core/platform.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>

namespace webradio {

std::vector<GenreRule> defaultGenres() {
    return {
        {"JAZZ", {"jazz", "blues", "swing", "soul", "funk"}},
        {"ROCK", {"rock", "metal", "punk", "alternative", "indie"}},
        {"CLASSIQUE", {"classical", "classique", "baroque", "opera", "symphonic"}},
        {"INFO", {"news", "info", "information", "talk", "politics", "actualites"}},
        {"\xC3\x89LECTRO",
         {"electronic", "electro", "house", "techno", "trance", "dance", "lounge", "chillout",
          "ambient"}},
        {"MONDE", {"world", "latin", "reggae", "african", "folk", "ethnic"}},
        {"POP", {"pop", "hits", "top 40", "charts", "variete", "chanson", "80s", "90s", "oldies"}},
        {"SPORT", {"sport", "sports", "football"}},
    };
}

namespace {

double bounded(const nlohmann::json& object, const char* key, double value, double low,
               double high) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number()) {
        return value;
    }
    return std::clamp(it->get<double>(), low, high);
}

} // namespace

bool parseEngineConfig(const std::string& jsonText, EngineConfig& config, std::string& error) {
    const nlohmann::json root = nlohmann::json::parse(jsonText, nullptr, false);
    if (!root.is_object()) {
        error = "configuration du tuner : JSON invalide";
        return false;
    }
    const auto section = [&](const char* name) {
        const auto it = root.find(name);
        return it != root.end() && it->is_object() ? *it : nlohmann::json::object();
    };

    const nlohmann::json band = section("bande");
    config.bandStations =
        static_cast<int>(bounded(band, "stations", config.bandStations, 1, 500));
    config.placesPerGenre =
        static_cast<int>(bounded(band, "places_par_genre", config.placesPerGenre, 0, 100));

    const nlohmann::json audio = section("audio");
    config.bufferCapacityS =
        bounded(audio, "tampon_capacite_s", config.bufferCapacityS, 1.0, 60.0);
    config.bufferStartS =
        bounded(audio, "tampon_demarrage_s", config.bufferStartS, 0.2, config.bufferCapacityS);
    config.vuReferenceDbfs =
        bounded(audio, "vu_reference_dbfs", config.vuReferenceDbfs, -40.0, 0.0);

    const nlohmann::json directory = section("annuaire");
    config.cacheHours = bounded(directory, "cache_h", config.cacheHours, 0.0, 24.0 * 365);
    const auto clicks = directory.find("compter_ecoutes");
    if (clicks != directory.end() && clicks->is_boolean()) {
        config.countClicks = clicks->get<bool>();
    }

    const auto genres = root.find("genres");
    if (genres != root.end() && genres->is_array()) {
        std::vector<GenreRule> rules;
        for (const nlohmann::json& item : *genres) {
            if (!item.is_object() || !item.contains("nom") || !item["nom"].is_string()) {
                continue;
            }
            GenreRule rule;
            rule.name = item["nom"].get<std::string>();
            const auto tags = item.find("tags");
            if (tags != item.end() && tags->is_array()) {
                for (const nlohmann::json& tag : *tags) {
                    if (tag.is_string()) {
                        rule.tags.push_back(tag.get<std::string>());
                    }
                }
            }
            if (!rule.name.empty()) {
                rules.push_back(std::move(rule));
            }
        }
        if (!rules.empty()) {
            config.genres = std::move(rules);
        }
    }
    return true;
}

bool isCountryCode(const std::string& code) {
    return code.size() == 2 && code[0] >= 'A' && code[0] <= 'Z' && code[1] >= 'A' &&
           code[1] <= 'Z';
}

InstallChoices parseInstallChoices(const std::string& text) {
    InstallChoices choices;
    std::istringstream lines(text);
    std::string line;
    bool first = true;
    while (std::getline(lines, line)) {
        // Marque d'ordre des octets ajoutée par certains éditeurs
        if (first && line.compare(0, 3, "\xEF\xBB\xBF") == 0) {
            line.erase(0, 3);
        }
        first = false;
        line = trim(line);
        const size_t equals = line.find('=');
        if (line.empty() || line[0] == '#' || equals == std::string::npos) {
            continue;
        }
        const std::string key = foldForSort(trim(line.substr(0, equals)));
        const std::string value = trim(line.substr(equals + 1));
        const std::string folded = foldForSort(value);
        if (key == "facade") {
            if (value == "1" || value == "2" || value == "3") {
                choices.facade = value[0] - '0';
            }
        } else if (key == "finition") {
            if (folded == "champagne" || folded == "argent" || folded == "noir" ||
                folded == "acajou") {
                choices.finish = folded;
            }
        } else if (key == "pays") {
            std::string code = value;
            for (char& c : code) {
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            }
            if (isCountryCode(code)) {
                choices.country = code;
            }
        } else if (key == "decodeurs_aac") {
            std::istringstream names(folded);
            std::string name;
            choices.aacDecoders.clear();
            while (std::getline(names, name, ',')) {
                name = trim(name);
                if (!name.empty()) {
                    choices.aacDecoders.push_back(name);
                }
            }
        } else if (key == "ffmpeg_aac_dossier") {
            choices.ffmpegAacDir = value;
        }
    }
    return choices;
}

std::filesystem::path installedRadioFile(const std::filesystem::path& executableDir) {
#if CDP_OS_WINDOWS
    return executableDir / "webradio.conf";
#else
    (void)executableDir;
    return "/etc/cdplat-in3d/webradio.conf";
#endif
}

} // namespace webradio
