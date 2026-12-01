#include "ui_support.h"

#include "../../core/platform_paths.h"

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace cdpui {

std::string readTextFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

fs::path findResourceRoot(const fs::path& marker) {
    std::vector<fs::path> candidates;
    const char* requested = std::getenv("CDPLAT_IN3D_WEBROOT");
    if (requested && requested[0] != '\0') {
        candidates.push_back(cdp::pathFromUtf8(requested));
    } else {
        candidates = cdp::webRootCandidates();
    }
    for (const fs::path& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(candidate / marker, ec)) {
            return candidate;
        }
    }
    return fs::path();
}

std::string preferredOutputDevice() {
    std::ifstream in(cdp::cacheFile("preferred_devices.json"), std::ios::binary);
    if (!in.is_open()) {
        return std::string();
    }
    const nlohmann::json root = nlohmann::json::parse(in, nullptr, false);
    if (!root.is_object()) {
        return std::string();
    }
    const auto it = root.find("output");
    return (it != root.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

bool saveInputPin(const std::string& pin) {
    std::ofstream out(cdp::cacheFile("input_pairing_pin.txt"), std::ios::trunc);
    out << pin;
    return out.good();
}

} // namespace cdpui
