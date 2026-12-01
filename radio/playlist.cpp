#include "playlist.h"

#include "text.h"

#include <sstream>

namespace webradio {

bool isWebUrl(const std::string& url) {
    const std::string lower = foldForSort(url.substr(0, 8));
    return lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0;
}

bool isPlaylistUrl(const std::string& url) {
    std::string path = url.substr(0, url.find_first_of("?#"));
    path = foldForSort(path);
    const auto ends = [&](const std::string& suffix) {
        return path.size() > suffix.size() &&
               path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0;
    };
    return ends(".pls") || ends(".m3u");
}

std::string firstPlaylistEntry(const std::string& content) {
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == '[') {
            continue;
        }
        // .pls : « File1=http://… »
        if (foldForSort(line.substr(0, 4)) == "file") {
            const size_t equals = line.find('=');
            line = equals == std::string::npos ? std::string() : trim(line.substr(equals + 1));
        }
        if (isWebUrl(line)) {
            return line;
        }
    }
    return {};
}

} // namespace webradio
