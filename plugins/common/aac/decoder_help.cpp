#include "decoder_help.h"

#include "core/platform.h"

#if CDP_OS_WINDOWS
  #include <windows.h>
#endif

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <sstream>

namespace cdpaac {

namespace {

std::string trim(const std::string& text) {
    const auto space = [](unsigned char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    size_t first = 0, last = text.size();
    while (first < last && space(static_cast<unsigned char>(text[first]))) {
        ++first;
    }
    while (last > first && space(static_cast<unsigned char>(text[last - 1]))) {
        --last;
    }
    return text.substr(first, last - first);
}

} // namespace

SystemInfo parseOsRelease(const std::string& content) {
    SystemInfo info;
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t equals = line.find('=');
        if (equals == std::string::npos) {
            continue;
        }
        const std::string key = line.substr(0, equals);
        std::string value = trim(line.substr(equals + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }
        if (key == "ID") {
            info.distro = value;
        } else if (key == "ID_LIKE") {
            info.distroLike = value;
        }
    }
    return info;
}

SystemInfo detectSystem() {
#if CDP_OS_WINDOWS
    SystemInfo info;
    info.windows = true;
    wchar_t edition[64] = {};
    DWORD size = sizeof(edition) - sizeof(wchar_t);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                     L"EditionID", RRF_RT_REG_SZ, nullptr, edition, &size) == ERROR_SUCCESS) {
        // Éditions « N » : CoreN, ProfessionalN, EnterpriseN…
        const std::wstring name = edition;
        info.windowsN = !name.empty() && name.back() == L'N';
    }
    return info;
#else
    std::string content;
    std::ifstream in("/etc/os-release");
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return parseOsRelease(content);
#endif
}

namespace {

const char* const kBuiltIn = R"json({
  "titre": "DÉCODEUR AAC ABSENT",
  "windows_n": ["Installez le Media Feature Pack de Windows",
                "(Paramètres › Applications ›",
                "Fonctionnalités facultatives)."],
  "windows": ["Installez une version complète de FFmpeg",
              "(bibliothèques partagées) et indiquez",
              "son dossier dans webradio.conf",
              "(ffmpeg_aac_dossier)."],
  "debian": ["Installez FFmpeg :", "sudo apt install ffmpeg"],
  "fedora": ["Installez FFmpeg :", "sudo dnf install ffmpeg-free",
             "ou depuis le dépôt RPM Fusion."],
  "linux": ["Installez le décodeur AAC de FFmpeg ou", "de GStreamer fourni par votre distribution."],
  "mention": ["Ces bibliothèques sont soumises à licence ;",
              "leur installation relève de l'utilisateur."]
})json";

std::vector<std::string> lines(const nlohmann::json& root, const char* key) {
    std::vector<std::string> out;
    const auto it = root.find(key);
    if (it != root.end() && it->is_array()) {
        for (const nlohmann::json& line : *it) {
            if (line.is_string()) {
                out.push_back(line.get<std::string>());
            }
        }
    }
    return out;
}

std::string family(const SystemInfo& system) {
    if (system.windows) {
        return system.windowsN ? "windows_n" : "windows";
    }
    const std::string all = ' ' + system.distro + ' ' + system.distroLike + ' ';
    for (const char* name : {" debian ", " ubuntu ", " raspbian "}) {
        if (all.find(name) != std::string::npos) {
            return "debian";
        }
    }
    for (const char* name : {" fedora ", " rhel ", " centos "}) {
        if (all.find(name) != std::string::npos) {
            return "fedora";
        }
    }
    return "linux";
}

} // namespace

std::vector<std::string> decoderHelp(const SystemInfo& system, const std::string& messagesJson) {
    const nlohmann::json builtIn = nlohmann::json::parse(kBuiltIn);
    const nlohmann::json custom = nlohmann::json::parse(messagesJson, nullptr, false);
    const auto pick = [&](const char* key) {
        if (custom.is_object()) {
            const std::vector<std::string> found = lines(custom, key);
            if (!found.empty()) {
                return found;
            }
        }
        return lines(builtIn, key);
    };
    std::string title = builtIn["titre"].get<std::string>();
    if (custom.is_object() && custom.contains("titre") && custom["titre"].is_string()) {
        title = custom["titre"].get<std::string>();
    }
    std::vector<std::string> out{title};
    for (const std::string& line : pick(family(system).c_str())) {
        out.push_back(line);
    }
    for (const std::string& line : pick("mention")) {
        out.push_back(line);
    }
    return out;
}

} // namespace cdpaac
