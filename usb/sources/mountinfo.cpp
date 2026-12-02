#include "mountinfo.h"

#include <cstdlib>
#include <sstream>

namespace cdpusb {

namespace {

// « \040 » → espace ; les autres octets sont conservés
std::string unescape(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\\' && i + 3 < text.size() + 0 && text[i + 1] >= '0' && text[i + 1] <= '3' &&
            text[i + 2] >= '0' && text[i + 2] <= '7' && text[i + 3] >= '0' && text[i + 3] <= '7') {
            out.push_back(static_cast<char>(((text[i + 1] - '0') << 6) | ((text[i + 2] - '0') << 3) |
                                            (text[i + 3] - '0')));
            i += 3;
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

} // namespace

std::vector<MountEntry> parseMountInfo(const std::string& text) {
    std::vector<MountEntry> entries;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        // Champs optionnels de longueur variable, puis « - », type et source
        const size_t separator = line.find(" - ");
        if (separator == std::string::npos) {
            continue;
        }
        std::istringstream left(line.substr(0, separator));
        std::istringstream right(line.substr(separator + 3));
        MountEntry entry;
        std::string root;
        std::string mountPoint;
        if (!(left >> entry.id >> entry.parent >> entry.device >> root >> mountPoint)) {
            continue;
        }
        entry.root = unescape(root);
        entry.mountPoint = unescape(mountPoint);
        if (!(right >> entry.fsType)) {
            continue;
        }
        std::string source;
        right >> source;
        entry.source = unescape(source);
        entries.push_back(std::move(entry));
    }
    return entries;
}

} // namespace cdpusb
