#include "display_settings.h"

#include "platform_paths.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <system_error>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace cdp {

namespace {

std::string normalized(const std::string& text) {
    size_t first = 0;
    size_t last = text.size();
    while (first < last && std::isspace(static_cast<unsigned char>(text[first]))) {
        ++first;
    }
    while (last > first && std::isspace(static_cast<unsigned char>(text[last - 1]))) {
        --last;
    }
    std::string out;
    for (size_t i = first; i < last; ++i) {
        const char c = text[i];
        out += (c == '/' || c == ':') ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string environmentValue(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

fs::path stateDirOverride() {
    const std::string value = environmentValue("CDPLAT_IN3D_STATE_DIR");
    return value.empty() ? fs::path() : pathFromUtf8(value);
}

} // namespace

bool parseScreenType(const std::string& text, ScreenType& out) {
    const std::string value = normalized(text);
    if (value == "4-3") {
        out = ScreenType::Ratio4x3;
    } else if (value == "16-9") {
        out = ScreenType::Ratio16x9;
    } else if (value == "16-10") {
        out = ScreenType::Ratio16x10;
    } else {
        return false;
    }
    return true;
}

bool parseHand(const std::string& text, Hand& out) {
    const std::string value = normalized(text);
    if (value == "droite") {
        out = Hand::Right;
    } else if (value == "gauche") {
        out = Hand::Left;
    } else {
        return false;
    }
    return true;
}

const char* toString(ScreenType screen) {
    switch (screen) {
    case ScreenType::Ratio16x9: return "16-9";
    case ScreenType::Ratio16x10: return "16-10";
    case ScreenType::Ratio4x3: break;
    }
    return "4-3";
}

const char* toString(Hand hand) { return hand == Hand::Left ? "gauche" : "droite"; }

PartialDisplaySettings fromText(const std::string& screen, const std::string& hand,
                                const char* origin, std::vector<std::string>& warnings) {
    PartialDisplaySettings result;
    if (!screen.empty()) {
        ScreenType value;
        if (parseScreenType(screen, value)) {
            result.screen = value;
        } else {
            warnings.push_back(std::string(origin) + " : type d'écran inconnu « " + screen +
                               " » (4-3, 16-9 ou 16-10 attendu), ignoré");
        }
    }
    if (!hand.empty()) {
        Hand value;
        if (parseHand(hand, value)) {
            result.hand = value;
        } else {
            warnings.push_back(std::string(origin) + " : main inconnue « " + hand +
                               " » (droite ou gauche attendu), ignorée");
        }
    }
    result.found = result.screen || result.hand;
    return result;
}

PartialDisplaySettings loadInstallerFile(const fs::path& file, std::vector<std::string>& warnings) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return {};
    }
    std::string screen, hand, line;
    while (std::getline(in, line)) {
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos || line[first] == '#') {
            continue;
        }
        const size_t equals = line.find('=', first);
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = normalized(line.substr(first, equals - first));
        std::string value = line.substr(equals + 1);
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ' || value.back() == '\t')) {
            value.pop_back();
        }
        if (key == "ecran") {
            screen = value;
        } else if (key == "main") {
            hand = value;
        }
    }
    PartialDisplaySettings result = fromText(screen, hand, "affichage.conf", warnings);
    result.found = true;
    return result;
}

PartialDisplaySettings loadUserFile(const fs::path& file, std::vector<std::string>& warnings) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return {};
    }
    std::stringstream text;
    text << in.rdbuf();
    const json root = json::parse(text.str(), nullptr, false);
    if (!root.is_object()) {
        warnings.push_back("affichage.json illisible : réglages ignorés");
        PartialDisplaySettings unreadable;
        unreadable.found = true;
        return unreadable;
    }
    const auto text_of = [&](const char* key) {
        if (!root.contains(key)) {
            return std::string();
        }
        if (!root[key].is_string()) {
            warnings.push_back(std::string("affichage.json : valeur invalide pour « ") + key + " »");
            return std::string();
        }
        return root[key].get<std::string>();
    };
    PartialDisplaySettings result =
        fromText(text_of("ecran"), text_of("main"), "affichage.json", warnings);
    result.found = true;
    return result;
}

bool saveUserFile(const fs::path& file, const DisplaySettings& settings) {
    std::error_code code;
    fs::create_directories(file.parent_path(), code);
    fs::path temporary = file;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out << json{{"ecran", toString(settings.screen)}, {"main", toString(settings.hand)}}.dump(2)
            << "\n";
        if (!out) {
            return false;
        }
    }
    fs::rename(temporary, file, code);
    return !code;
}

DisplaySettings resolveDisplaySettings(const PartialDisplaySettings& option,
                                       const PartialDisplaySettings& environment,
                                       const PartialDisplaySettings& user,
                                       const PartialDisplaySettings& installer) {
    DisplaySettings result;
    for (const PartialDisplaySettings* source : {&installer, &user, &environment, &option}) {
        if (source->screen) {
            result.screen = *source->screen;
        }
        if (source->hand) {
            result.hand = *source->hand;
        }
    }
    return result;
}

fs::path displayUserFile() {
    const fs::path state = stateDirOverride();
    return (state.empty() ? settingsDir() : state) / "affichage.json";
}

fs::path displayInstallerFile() {
    const fs::path state = stateDirOverride();
    if (!state.empty()) {
        return state / "affichage.conf";
    }
#if defined(_WIN32)
    return executableDir() / "affichage.conf";
#else
    return fs::path("/etc/cdplat-in3d/affichage.conf");
#endif
}

DisplaySettings loadDisplaySettings(const std::string& optionScreen, const std::string& optionHand,
                                    std::vector<std::string>& warnings) {
    return resolveDisplaySettings(
        fromText(optionScreen, optionHand, "option de lancement", warnings),
        fromText(environmentValue("CDPLAT_IN3D_ECRAN"), environmentValue("CDPLAT_IN3D_MAIN"),
                 "variable d'environnement", warnings),
        loadUserFile(displayUserFile(), warnings),
        loadInstallerFile(displayInstallerFile(), warnings));
}

} // namespace cdp
