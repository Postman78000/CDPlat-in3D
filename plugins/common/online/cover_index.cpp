#include "cover_index.h"

#include "sha1.h"
#include "core/platform_paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace fs = std::filesystem;

namespace cdp {

namespace {

// Décode un point de code UTF-8 en avançant `at` ; un octet invalide est rendu tel quel
uint32_t decode(const std::string& text, size_t& at) {
    const unsigned char first = static_cast<unsigned char>(text[at]);
    int extra = 0;
    uint32_t cp = first;
    if (first >= 0xF0 && first < 0xF8) {
        extra = 3;
        cp = first & 0x07u;
    } else if (first >= 0xE0 && first < 0xF0) {
        extra = 2;
        cp = first & 0x0Fu;
    } else if (first >= 0xC0 && first < 0xE0) {
        extra = 1;
        cp = first & 0x1Fu;
    }
    // Un octet isolé, ou une séquence tronquée
    if (extra == 0 || at + static_cast<size_t>(extra) >= text.size()) {
        ++at;
        return first;
    }
    for (int i = 1; i <= extra; ++i) {
        const unsigned char next = static_cast<unsigned char>(text[at + static_cast<size_t>(i)]);
        if ((next & 0xC0) != 0x80) {
            ++at;
            return first;
        }
        cp = (cp << 6) | (next & 0x3Fu);
    }
    at += static_cast<size_t>(extra) + 1;
    return cp;
}

void append(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// Lettres latines accentuées -> ASCII ; nullptr : pas de correspondance
const char* latin(uint32_t cp) {
    static const char* const latin1[] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",   // C0
        "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "ss",   // D0
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",   // E0
        "d", "n", "o", "o", "o", "o", "o", "", "o", "u", "u", "u", "u", "y", "th", "y"};   // F0
    if (cp >= 0xC0 && cp <= 0xFF) {
        return latin1[cp - 0xC0];
    }
    if (cp < 0x100 || cp > 0x17F) {
        return nullptr;
    }
    struct Range {
        uint32_t from, to;
        const char* base;
    };
    static const Range ranges[] = {
        {0x100, 0x105, "a"}, {0x106, 0x10D, "c"}, {0x10E, 0x111, "d"}, {0x112, 0x11B, "e"},
        {0x11C, 0x123, "g"}, {0x124, 0x127, "h"}, {0x128, 0x131, "i"}, {0x132, 0x133, "ij"},
        {0x134, 0x135, "j"}, {0x136, 0x138, "k"}, {0x139, 0x142, "l"}, {0x143, 0x14B, "n"},
        {0x14C, 0x151, "o"}, {0x152, 0x153, "oe"}, {0x154, 0x159, "r"}, {0x15A, 0x161, "s"},
        {0x162, 0x167, "t"}, {0x168, 0x173, "u"}, {0x174, 0x175, "w"}, {0x176, 0x178, "y"},
        {0x179, 0x17E, "z"}, {0x17F, 0x17F, "s"}};
    for (const Range& r : ranges) {
        if (cp >= r.from && cp <= r.to) {
            return r.base;
        }
    }
    return nullptr;
}

uint32_t lower(uint32_t cp) {
    if ((cp >= 0x410 && cp <= 0x42F) || (cp >= 0x391 && cp <= 0x3A9)) {
        return cp + 0x20;       // cyrillique, grec
    }
    return cp;
}

// Un seul fichier d'index pour tout le programme : verrou commun et copie en mémoire, relue
// quand le fichier change
std::mutex indexMutex;

struct Loaded {
    fs::file_time_type stamp{};
    std::uintmax_t size{static_cast<std::uintmax_t>(-1)};
    std::map<std::string, std::string> entries;
};

std::map<std::string, Loaded>& loadedFiles() {
    static std::map<std::string, Loaded> files;
    return files;
}

Loaded& load(const fs::path& file) {
    Loaded& loaded = loadedFiles()[file.string()];
    std::error_code error;
    const auto stamp = fs::last_write_time(file, error);
    const auto size = error ? static_cast<std::uintmax_t>(-1) : fs::file_size(file, error);
    if (error) {
        loaded.entries.clear();
        loaded.size = static_cast<std::uintmax_t>(-1);
        return loaded;
    }
    if (stamp == loaded.stamp && size == loaded.size) {
        return loaded;
    }
    loaded.stamp = stamp;
    loaded.size = size;
    loaded.entries.clear();
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    const nlohmann::json root = nlohmann::json::parse(content.str(), nullptr, false);
    if (root.is_object()) {
        for (auto it = root.begin(); it != root.end(); ++it) {
            if (it.value().is_string() && CoverIndex::validBaseName(it.value().get<std::string>())) {
                loaded.entries[it.key()] = it.value().get<std::string>();
            }
        }
    }
    return loaded;
}

} // namespace

std::string normalizeForCover(const std::string& utf8) {
    std::string out;
    bool pendingSpace = false;
    const auto put = [&](const std::string& piece) {
        if (pendingSpace && !out.empty()) {
            out.push_back(' ');
        }
        pendingSpace = false;
        out += piece;
    };
    for (size_t at = 0; at < utf8.size();) {
        uint32_t cp = decode(utf8, at);
        if (cp < 0x80) {
            if (cp >= 'A' && cp <= 'Z') {
                cp += 'a' - 'A';
            }
            if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9')) {
                put(std::string(1, static_cast<char>(cp)));
            } else {
                pendingSpace = true;
            }
            continue;
        }
        if (const char* base = latin(cp)) {
            if (*base) {
                put(base);
            } else {
                pendingSpace = true;
            }
            continue;
        }
        std::string piece;
        append(piece, lower(cp));
        put(piece);
    }
    return out;
}

std::string coverKey(const std::string& artist, const std::string& album) {
    return sha1Hex(normalizeForCover(artist) + "|" + normalizeForCover(album));
}

CoverIndex::CoverIndex(fs::path file) : file_(std::move(file)) {
    if (file_.empty()) {
        file_ = cacheFile("cover_index.json");
    }
}

bool CoverIndex::validBaseName(const std::string& name) {
    return !name.empty() && name.size() <= 96 &&
           std::all_of(name.begin(), name.end(), [](unsigned char c) {
               return std::isalnum(c) || c == '-' || c == '_';
           });
}

std::string CoverIndex::lookup(const std::string& key) const {
    std::lock_guard<std::mutex> lock(indexMutex);
    const Loaded& loaded = load(file_);
    const auto it = loaded.entries.find(key);
    return it == loaded.entries.end() ? std::string() : it->second;
}

bool CoverIndex::record(const std::string& key, const std::string& baseName) {
    if (key.empty() || !validBaseName(baseName)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(indexMutex);
    Loaded& loaded = load(file_);
    const auto existing = loaded.entries.find(key);
    if (existing != loaded.entries.end() && existing->second == baseName) {
        return true;
    }
    loaded.entries[key] = baseName;
    nlohmann::json root = nlohmann::json::object();
    for (const auto& [k, v] : loaded.entries) {
        root[k] = v;
    }
    std::error_code error;
    fs::create_directories(file_.parent_path(), error);
    fs::path partial = file_;
    partial += ".partiel";
    {
        std::ofstream out(partial, std::ios::binary | std::ios::trunc);
        out << root.dump();
        if (!out) {
            return false;
        }
    }
    fs::rename(partial, file_, error);
    if (error) {
        fs::remove(partial, error);
        return false;
    }
    // Ce qui vient d'être écrit est déjà en mémoire : la signature suit
    loaded.stamp = fs::last_write_time(file_, error);
    loaded.size = fs::file_size(file_, error);
    return true;
}

} // namespace cdp
