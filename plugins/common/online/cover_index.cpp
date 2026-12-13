#include "cover_index.h"

#include "sha1.h"
#include "core/platform_paths.h"
#include "core/sqlite_statement.h"
#include "core/user_db.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <map>
#include <memory>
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

// Connexions du processus : une par base, ouverte à la demande. Toutes les opérations passent
// par `indexMutex` ; l'ancien `cover_index.json` et les images du dossier de cache sont repris à
// la première ouverture de chaque base
std::mutex indexMutex;

constexpr const char* kImportSource = "cover-index-json";

bool createSchema(UserDb& db) {
    return db.exec("CREATE TABLE IF NOT EXISTS cover_index (key TEXT PRIMARY KEY, "
                   "base_name TEXT NOT NULL)");
}

// Ancien index : { "clé": "nom" }. Un nom piégé (chemin) est ignoré
int importJson(UserDb& db, const fs::path& jsonFile) {
    std::ifstream in(jsonFile, std::ios::binary);
    if (!in) {
        return 0;
    }
    std::ostringstream content;
    content << in.rdbuf();
    const nlohmann::json root = nlohmann::json::parse(content.str(), nullptr, false);
    if (!root.is_object()) {
        return 0;
    }
    if (!db.exec("BEGIN")) {
        return -1;
    }
    int added = 0;
    SqlStatement st(db.handle(), "INSERT OR IGNORE INTO cover_index (key, base_name) VALUES (?, ?)");
    for (auto it = root.begin(); st.ok() && it != root.end(); ++it) {
        if (!it.value().is_string() || !CoverIndex::validBaseName(it.value().get<std::string>()) ||
            it.key().empty()) {
            continue;
        }
        st.reset();
        st.bindText(it.key());
        st.bindText(it.value().get<std::string>());
        if (st.step() != SQLITE_DONE) {
            db.exec("ROLLBACK");
            return -1;
        }
        added += sqlite3_changes(db.handle());
    }
    if (!st.ok() || !db.exec("COMMIT")) {
        db.exec("ROLLBACK");
        return -1;
    }
    return added;
}

// Les images du dossier de cache rejoignent le dossier des pochettes, à côté de la base :
// déplacées une à une (reprise possible), jamais écrasées
void moveCoverImages(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    if (from == to || !fs::is_directory(from, ec)) {
        return;
    }
    fs::create_directories(to, ec);
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (name.rfind("cover_", 0) != 0 || name.rfind("cover_index", 0) == 0 || !it->is_regular_file(ec) ||
            it->path().extension() == ".json" || it->path().extension() == ".partiel") {
            continue;
        }
        const fs::path target = to / it->path().filename();
        if (!fs::exists(target, ec)) {
            fs::rename(it->path(), target, ec);
        }
    }
}

std::map<std::string, std::unique_ptr<UserDb>>& connections() {
    static std::map<std::string, std::unique_ptr<UserDb>> all;
    return all;
}

// À appeler avec `indexMutex` pris
UserDb* database(const fs::path& file) {
    auto& all = connections();
    const auto known = all.find(file.string());
    if (known != all.end()) {
        return known->second.get();
    }
    std::string error;
    std::unique_ptr<UserDb> db = UserDb::open(file, error);
    if (!db) {
        return nullptr;
    }
    UserDb::Domain domain;
    domain.name = "cover_index";
    domain.version = 1;
    domain.create = &createSchema;
    domain.migrate = [](UserDb&, int) { return false; };
    const UserDb::Schema schema = db->ensureDomain(domain, error);
    if (schema == UserDb::Schema::Failed) {
        return nullptr;
    }
    if (schema != UserDb::Schema::Newer && !db->imported(kImportSource)) {
        const bool application = file == dataDirPath() / "cdplat.db";
        const fs::path legacyDir = application ? cacheDir() : file.parent_path();
        if (importJson(*db, legacyDir / "cover_index.json") >= 0) {
            db->markImported(kImportSource);
        }
        if (application) {
            moveCoverImages(legacyDir, coverDir());
        }
    }
    UserDb* result = db.get();
    all[file.string()] = std::move(db);
    return result;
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

fs::path coverIndexFile(const fs::path& imagesDir) {
    return imagesDir == dataDirPath() / "covers" ? dataDirPath() / "cdplat.db" : imagesDir / "cdplat.db";
}

CoverIndex::CoverIndex(fs::path file) : file_(std::move(file)) {
    if (file_.empty()) {
        file_ = userDbFile();
    }
}

void CoverIndex::closeAll() {
    std::lock_guard<std::mutex> lock(indexMutex);
    connections().clear();
}

bool CoverIndex::validBaseName(const std::string& name) {
    return !name.empty() && name.size() <= 96 &&
           std::all_of(name.begin(), name.end(), [](unsigned char c) {
               return std::isalnum(c) || c == '-' || c == '_';
           });
}

std::string CoverIndex::lookup(const std::string& key) const {
    std::lock_guard<std::mutex> lock(indexMutex);
    UserDb* db = database(file_);
    if (!db) {
        return std::string();
    }
    SqlStatement st(db->handle(), "SELECT base_name FROM cover_index WHERE key=?");
    st.bindText(key);
    if (!st.ok() || st.step() != SQLITE_ROW) {
        return std::string();
    }
    st.startRow();
    const std::string name = st.text();
    return validBaseName(name) ? name : std::string();
}

bool CoverIndex::record(const std::string& key, const std::string& baseName) {
    if (key.empty() || !validBaseName(baseName)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(indexMutex);
    UserDb* db = database(file_);
    if (!db) {
        return false;
    }
    SqlStatement st(db->handle(), "INSERT OR REPLACE INTO cover_index (key, base_name) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    st.bindText(baseName);
    return st.step() == SQLITE_DONE;
}

} // namespace cdp
