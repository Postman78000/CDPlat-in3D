#include "CdDiscStore.hpp"

#include "core/platform_paths.h"
#include "core/sqlite_statement.h"
#include "core/user_db.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>

namespace cdp {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

constexpr const char* kImportSource = "cd-musicbrainz-json";

bool createSchema(UserDb& db) {
    return db.exec("CREATE TABLE IF NOT EXISTS cd_discs (disc_id TEXT PRIMARY KEY, "
                   "artist TEXT NOT NULL, album TEXT NOT NULL, release_id TEXT NOT NULL DEFAULT '', "
                   "saved_at INTEGER NOT NULL DEFAULT 0)") &&
           db.exec("CREATE TABLE IF NOT EXISTS cd_tracks (disc_id TEXT NOT NULL, position INTEGER NOT NULL, "
                   "title TEXT NOT NULL, PRIMARY KEY (disc_id, position)) WITHOUT ROWID");
}

int64_t now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

// Écrit un disque ; l'appelant gère la transaction. `replace` faux : un disque déjà connu reste
bool writeDisc(UserDb& db, const MusicBrainzDiscInfo& info, bool replace) {
    SqlStatement disc(db.handle(),
                      replace ? "INSERT OR REPLACE INTO cd_discs (disc_id, artist, album, release_id, saved_at) "
                                "VALUES (?, ?, ?, ?, ?)"
                              : "INSERT OR IGNORE INTO cd_discs (disc_id, artist, album, release_id, saved_at) "
                                "VALUES (?, ?, ?, ?, ?)");
    if (!disc.ok()) {
        return false;
    }
    disc.bindText(info.discId);
    disc.bindText(info.artist);
    disc.bindText(info.album);
    disc.bindText(info.releaseId);
    disc.bindInt(now());
    if (disc.step() != SQLITE_DONE) {
        return false;
    }
    if (!replace && sqlite3_changes(db.handle()) == 0) {
        return true;                                    // déjà connu : ses pistes aussi
    }
    {
        SqlStatement clear(db.handle(), "DELETE FROM cd_tracks WHERE disc_id=?");
        if (!clear.ok()) {
            return false;
        }
        clear.bindText(info.discId);
        if (clear.step() != SQLITE_DONE) {
            return false;
        }
    }
    SqlStatement track(db.handle(), "INSERT INTO cd_tracks (disc_id, position, title) VALUES (?, ?, ?)");
    if (!track.ok()) {
        return false;
    }
    int position = 0;
    for (const std::string& title : info.trackTitles) {
        track.reset();
        track.bindText(info.discId);
        track.bindInt(++position);
        track.bindText(title);
        if (track.step() != SQLITE_DONE) {
            return false;
        }
    }
    return true;
}

// Connexion du processus à la base unique : ouverte à la demande, rouverte si le dossier de
// données change (tests, diagnostic). Les accès passent tous par `mutex`
struct Shared {
    std::mutex mutex;
    std::unique_ptr<UserDb> db;
    fs::path file;
};

Shared& shared() {
    static Shared instance;
    return instance;
}

// À appeler avec `mutex` pris
UserDb* database(Shared& s) {
    const fs::path wanted = userDbFile();
    if (s.db && s.file == wanted) {
        return s.db.get();
    }
    s.db.reset();
    std::string error;
    std::unique_ptr<UserDb> db = UserDb::open(wanted, error);
    if (!db) {
        return nullptr;
    }
    UserDb::Domain domain;
    domain.name = "cd";
    domain.version = 1;
    domain.create = &createSchema;
    domain.migrate = [](UserDb&, int) { return false; };
    const UserDb::Schema schema = db->ensureDomain(domain, error);
    if (schema == UserDb::Schema::Failed) {
        return nullptr;
    }
    // Premier lancement après la mise à jour : anciens fichiers du dossier de cache
    if (schema != UserDb::Schema::Newer && !db->imported(kImportSource)) {
        if (CdDiscStore::importLegacy(*db, cacheDir()) >= 0) {
            db->markImported(kImportSource);
        }
    }
    s.file = wanted;
    s.db = std::move(db);
    return s.db.get();
}

std::string text(const json& node, const char* key) {
    const auto it = node.find(key);
    return it != node.end() && it->is_string() ? it->get<std::string>() : std::string();
}

} // namespace

bool CdDiscStore::load(const std::string& discId, MusicBrainzDiscInfo& info) {
    if (discId.empty()) {
        return false;
    }
    Shared& s = shared();
    std::lock_guard<std::mutex> lock(s.mutex);
    UserDb* db = database(s);
    if (!db) {
        return false;
    }
    MusicBrainzDiscInfo found;
    found.discId = discId;
    {
        SqlStatement st(db->handle(), "SELECT artist, album, release_id FROM cd_discs WHERE disc_id=?");
        if (!st.ok()) {
            return false;
        }
        st.bindText(discId);
        if (st.step() != SQLITE_ROW) {
            return false;
        }
        st.startRow();
        found.artist = st.text();
        found.album = st.text();
        found.releaseId = st.text();
    }
    {
        SqlStatement st(db->handle(), "SELECT title FROM cd_tracks WHERE disc_id=? ORDER BY position");
        if (st.ok()) {
            st.bindText(discId);
            while (st.step() == SQLITE_ROW) {
                st.startRow();
                found.trackTitles.push_back(st.text());
            }
        }
    }
    found.found = !found.album.empty() || !found.artist.empty() || !found.trackTitles.empty();
    if (!found.found) {
        return false;
    }
    info = std::move(found);
    return true;
}

void CdDiscStore::save(const MusicBrainzDiscInfo& info) {
    if (!info.found || info.discId.empty()) {
        return;
    }
    Shared& s = shared();
    std::lock_guard<std::mutex> lock(s.mutex);
    UserDb* db = database(s);
    if (!db) {
        return;
    }
    if (!db->exec("BEGIN") || !writeDisc(*db, info, true) || !db->exec("COMMIT")) {
        db->exec("ROLLBACK");
    }
}

void CdDiscStore::close() {
    Shared& s = shared();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.db.reset();
}

int CdDiscStore::importLegacy(UserDb& db, const fs::path& directory) {
    std::error_code ec;
    if (!fs::is_directory(directory, ec)) {
        return 0;
    }
    std::vector<MusicBrainzDiscInfo> discs;
    for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().u8string();
        if (name.rfind("musicbrainz_", 0) != 0 || it->path().extension() != ".json") {
            continue;
        }
        const std::string discId = name.substr(12, name.size() - 12 - 5);
        std::ifstream in(it->path(), std::ios::binary);
        const json data = in.is_open() ? json::parse(in, nullptr, false) : json();
        if (discId.empty() || data.is_discarded() || !data.is_object()) {
            continue;
        }
        MusicBrainzDiscInfo disc;
        disc.discId = discId;
        disc.artist = text(data, "artist");
        disc.album = text(data, "album");
        disc.releaseId = text(data, "releaseid");
        const auto tracks = data.find("tracks");
        if (tracks != data.end() && tracks->is_array()) {
            for (const json& title : *tracks) {
                disc.trackTitles.push_back(title.is_string() ? title.get<std::string>() : std::string());
            }
        }
        disc.found = !disc.album.empty() || !disc.artist.empty() || !disc.trackTitles.empty();
        if (disc.found) {
            discs.push_back(std::move(disc));
        }
    }
    int added = 0;
    if (!db.exec("BEGIN")) {
        return -1;
    }
    for (const MusicBrainzDiscInfo& disc : discs) {
        const int before = sqlite3_total_changes(db.handle());
        if (!writeDisc(db, disc, false)) {
            db.exec("ROLLBACK");
            return -1;
        }
        added += sqlite3_total_changes(db.handle()) > before ? 1 : 0;
    }
    if (!db.exec("COMMIT")) {
        db.exec("ROLLBACK");
        return -1;
    }
    return added;
}

} // namespace cdp
