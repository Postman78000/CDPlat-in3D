#include "usb_settings.h"

#include "core/platform.h"
#include "core/platform_paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace cdpusb {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

fs::path stateDirOverride() {
    const char* value = std::getenv("CDPLAT_IN3D_STATE_DIR");
    return (value && value[0] != '\0') ? cdp::pathFromUtf8(value) : fs::path();
}

bool validReplayGain(const std::string& mode) {
    return mode == "auto" || mode == "piste" || mode == "album" || mode == "arret";
}

} // namespace

fs::path usbSettingsFile() {
    const fs::path state = stateDirOverride();
    return (state.empty() ? cdp::settingsDir() : state) / "usb.json";
}

fs::path usbDatabaseFile() {
    return cdp::userDbFile();
}

fs::path usbLegacyDatabaseFile() {
    const fs::path state = stateDirOverride();
    return state.empty() ? cdp::cacheFile("usb.db") : state / "usb.db";
}

fs::path usbInstallerFile() {
    const fs::path state = stateDirOverride();
    if (!state.empty()) {
        return state / "usb.conf";
    }
#if CDP_OS_WINDOWS
    return cdp::executableDir() / "usb.conf";
#else
    return fs::path("/etc/cdplat-in3d/usb.conf");
#endif
}

InstallerConf loadInstallerConf(const fs::path& file) {
    InstallerConf conf;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return conf;
    }
    conf.found = true;
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') {
            continue;
        }
        const size_t equals = line.find('=', first);
        if (equals == std::string::npos) {
            continue;
        }
        std::string key = line.substr(first, equals - first);
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) {
            key.pop_back();
        }
        if (key == "contact") {
            const size_t value = line.find_first_not_of(" \t", equals + 1);
            conf.contact = value == std::string::npos ? std::string() : line.substr(value);
        }
    }
    return conf;
}

fs::path usbCoverCacheDir() {
    // Les images restent à côté de la base unique, dans le dossier de données persistant
    return cdp::coverDir();
}

LoadedSettings loadSettings(const fs::path& file) {
    LoadedSettings result;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return result;
    }
    std::stringstream text;
    text << in.rdbuf();
    json root;
    try {
        root = json::parse(text.str());
    } catch (const std::exception&) {
        result.warnings.push_back("usb.json illisible : valeurs par défaut");
        return result;
    }
    result.found = true;
    if (!root.is_object()) {
        result.warnings.push_back("usb.json : objet attendu");
        return result;
    }
    UsbSettings& s = result.settings;
    const auto warn = [&](const char* key) {
        result.warnings.push_back(std::string("usb.json : valeur invalide pour « ") + key + " »");
    };
    if (root.contains("contact")) {
        if (root["contact"].is_string()) {
            s.contact = root["contact"].get<std::string>();
        } else {
            warn("contact");
        }
    }
    if (root.contains("replaygain")) {
        if (root["replaygain"].is_string() && validReplayGain(root["replaygain"].get<std::string>())) {
            s.replayGain = root["replaygain"].get<std::string>();
        } else {
            warn("replaygain");
        }
    }
    const auto number = [&](const char* key, float low, float high, float& out) {
        if (!root.contains(key)) {
            return;
        }
        if (root[key].is_number() && root[key].get<double>() >= low && root[key].get<double>() <= high) {
            out = static_cast<float>(root[key].get<double>());
        } else {
            warn(key);
        }
    };
    number("preampli_db", -15.0f, 15.0f, s.preampDb);
    number("gain_sans_tag_db", -15.0f, 0.0f, s.untaggedDb);
    const auto flag = [&](const char* key, bool& out) {
        if (!root.contains(key)) {
            return;
        }
        if (root[key].is_boolean()) {
            out = root[key].get<bool>();
        } else {
            warn(key);
        }
    };
    flag("pochettes_locales", s.localCovers);
    flag("sons_interface", s.uiSounds);
    flag("animations", s.animations);
    if (root.contains("cles_virtuelles")) {
        if (!root["cles_virtuelles"].is_array()) {
            warn("cles_virtuelles");
        } else {
            for (const json& item : root["cles_virtuelles"]) {
                if (!item.is_object() || !item.contains("chemin") || !item["chemin"].is_string() ||
                    item["chemin"].get<std::string>().empty()) {
                    warn("cles_virtuelles");
                    continue;
                }
                VirtualKeyEntry entry;
                entry.path = item["chemin"].get<std::string>();
                if (item.contains("nom") && item["nom"].is_string()) {
                    entry.name = item["nom"].get<std::string>();
                }
                const bool duplicate = std::any_of(s.virtualKeys.begin(), s.virtualKeys.end(),
                                                   [&](const VirtualKeyEntry& e) { return e.path == entry.path; });
                if (!duplicate && s.virtualKeys.size() < kMaxVirtualKeys) {
                    s.virtualKeys.push_back(std::move(entry));
                }
            }
        }
    }
    return result;
}

bool saveSettings(const fs::path& file, const UsbSettings& s) {
    json root;
    root["contact"] = s.contact;
    root["replaygain"] = s.replayGain;
    root["preampli_db"] = s.preampDb;
    root["gain_sans_tag_db"] = s.untaggedDb;
    root["pochettes_locales"] = s.localCovers;
    root["sons_interface"] = s.uiSounds;
    root["animations"] = s.animations;
    root["cles_virtuelles"] = json::array();
    for (const VirtualKeyEntry& key : s.virtualKeys) {
        root["cles_virtuelles"].push_back({{"chemin", key.path}, {"nom", key.name}});
    }
    std::error_code ec;
    if (file.has_parent_path()) {
        fs::create_directories(file.parent_path(), ec);
    }
    fs::path temporary = file;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out) {
            return false;
        }
        out << root.dump(2) << '\n';
        out.flush();
        if (!out) {
            return false;
        }
    }
    fs::rename(temporary, file, ec);
    if (ec) {
        fs::remove(temporary, ec);
        return false;
    }
    return true;
}

} // namespace cdpusb
