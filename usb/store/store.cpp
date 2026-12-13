#include "store.h"

#include <sqlite3.h>

#include <algorithm>
#include <cstring>
#include <set>
#include <system_error>

namespace cdpusb {

namespace fs = std::filesystem;

namespace {

constexpr int kBusyTimeoutMs = 3000;

// Champs de texte puis champs numériques de ResolvedTrack, dans l'ordre des colonnes
const char* const kTextFields[] = {"albumartist", "artist", "album", "title", "genre"};
const char* const kNumberFields[] = {"track", "disc", "year"};

class Statement {
public:
    Statement(sqlite3* db, const std::string& sql) {
        ok_ = sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt_, nullptr) == SQLITE_OK;
    }
    ~Statement() { sqlite3_finalize(stmt_); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    bool ok() const { return ok_; }
    sqlite3_stmt* get() const { return stmt_; }

    void bindText(const std::string& value) {
        sqlite3_bind_text(stmt_, ++bind_, value.c_str(), static_cast<int>(value.size()),
                          SQLITE_TRANSIENT);
    }
    void bindInt(int64_t value) { sqlite3_bind_int64(stmt_, ++bind_, value); }
    void bindReal(double value) { sqlite3_bind_double(stmt_, ++bind_, value); }
    void bindBlob(const std::string& value) {
        sqlite3_bind_blob(stmt_, ++bind_, value.data(), static_cast<int>(value.size()),
                          SQLITE_TRANSIENT);
    }

    // SQLITE_ROW, SQLITE_DONE ou une erreur
    int step() { return sqlite3_step(stmt_); }
    void reset() {
        sqlite3_reset(stmt_);
        sqlite3_clear_bindings(stmt_);
        bind_ = 0;
    }

    std::string text() {
        const unsigned char* value = sqlite3_column_text(stmt_, column_);
        const int size = sqlite3_column_bytes(stmt_, column_++);
        return value ? std::string(reinterpret_cast<const char*>(value),
                                   static_cast<size_t>(size))
                     : std::string();
    }
    int64_t integer() { return sqlite3_column_int64(stmt_, column_++); }
    double real() { return sqlite3_column_double(stmt_, column_++); }
    std::string blob() {
        const void* value = sqlite3_column_blob(stmt_, column_);
        const int size = sqlite3_column_bytes(stmt_, column_++);
        return value ? std::string(static_cast<const char*>(value), static_cast<size_t>(size))
                     : std::string();
    }
    void startRow() { column_ = 0; }

private:
    sqlite3_stmt* stmt_{nullptr};
    bool ok_{false};
    int bind_{0};
    int column_{0};
};

std::string trackColumns() {
    std::string columns =
        "key_id, path, size, mtime, status, album_dir, duration, raw_title, raw_artist, "
        "raw_albumartist, raw_album, raw_genre, raw_track, raw_disc, raw_year";
    for (const char* name : kTextFields) {
        columns += std::string(", ") + name + ", " + name + "_src, " + name + "_conf";
    }
    for (const char* name : kNumberFields) {
        columns += std::string(", ") + name + ", " + name + "_src, " + name + "_conf";
    }
    return columns;
}

std::string trackDefinition() {
    std::string sql =
        "CREATE TABLE IF NOT EXISTS tracks (key_id TEXT NOT NULL, path TEXT NOT NULL, "
        "size INTEGER NOT NULL, mtime INTEGER NOT NULL, status INTEGER NOT NULL, "
        "album_dir TEXT NOT NULL, duration REAL NOT NULL, raw_title TEXT NOT NULL, "
        "raw_artist TEXT NOT NULL, raw_albumartist TEXT NOT NULL, raw_album TEXT NOT NULL, "
        "raw_genre TEXT NOT NULL, raw_track INTEGER NOT NULL, raw_disc INTEGER NOT NULL, "
        "raw_year INTEGER NOT NULL";
    for (const char* name : kTextFields) {
        sql += std::string(", ") + name + " TEXT NOT NULL, " + name +
               "_src INTEGER NOT NULL, " + name + "_conf INTEGER NOT NULL";
    }
    for (const char* name : kNumberFields) {
        sql += std::string(", ") + name + " INTEGER NOT NULL, " + name +
               "_src INTEGER NOT NULL, " + name + "_conf INTEGER NOT NULL";
    }
    sql += ", PRIMARY KEY (key_id, path)) WITHOUT ROWID";
    return sql;
}

const char* const kResumeDefinition =
    "CREATE TABLE IF NOT EXISTS resume (key_id TEXT PRIMARY KEY, "
    "track_path TEXT NOT NULL DEFAULT '', position REAL NOT NULL DEFAULT 0, "
    "scope_kind INTEGER NOT NULL DEFAULT 0, scope_value TEXT NOT NULL DEFAULT '', "
    "shuffle INTEGER NOT NULL DEFAULT 0, repeat INTEGER NOT NULL DEFAULT 0, "
    "replaygain INTEGER NOT NULL DEFAULT 0, seed INTEGER NOT NULL DEFAULT 0, "
    "volume INTEGER NOT NULL DEFAULT 80, order_pos INTEGER NOT NULL DEFAULT 0, "
    "scope_size INTEGER NOT NULL DEFAULT 0, saved_at INTEGER NOT NULL DEFAULT 0)";
const char* const kOrderDefinition =
    "CREATE TABLE IF NOT EXISTS resume_order (key_id TEXT PRIMARY KEY, data BLOB NOT NULL)";
const char* const kMetaDefinition =
    "CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT NOT NULL)";

const char* const kCoverMissDefinition =
    "CREATE TABLE IF NOT EXISTS cover_miss (key TEXT PRIMARY KEY, until INTEGER NOT NULL)";

const char* const kCoverJobDefinition =
    "CREATE TABLE IF NOT EXISTS cover_jobs (id TEXT PRIMARY KEY, artist TEXT NOT NULL, "
    "album TEXT NOT NULL, year INTEGER NOT NULL, track_count INTEGER NOT NULL, "
    "titles TEXT NOT NULL, state INTEGER NOT NULL DEFAULT 0, cache_name TEXT NOT NULL DEFAULT '', "
    "mb_title TEXT NOT NULL DEFAULT '', mb_year INTEGER NOT NULL DEFAULT 0)";

void bindText(Statement& st, const TextField& field) {
    st.bindText(field.value);
    st.bindInt(static_cast<int>(field.source));
    st.bindInt(field.confidence);
}

void bindNumber(Statement& st, const NumberField& field) {
    st.bindInt(field.value);
    st.bindInt(static_cast<int>(field.source));
    st.bindInt(field.confidence);
}

TextField readText(Statement& st) {
    TextField field;
    field.value = st.text();
    field.source = static_cast<Source>(st.integer());
    field.confidence = static_cast<int>(st.integer());
    return field;
}

NumberField readNumber(Statement& st) {
    NumberField field;
    field.value = static_cast<int>(st.integer());
    field.source = static_cast<Source>(st.integer());
    field.confidence = static_cast<int>(st.integer());
    return field;
}

std::string encodeOrder(const std::vector<uint32_t>& order) {
    std::string data;
    data.reserve(order.size() * 4);
    for (const uint32_t value : order) {
        for (int shift = 0; shift < 32; shift += 8) {
            data.push_back(static_cast<char>((value >> shift) & 0xFF));
        }
    }
    return data;
}

std::vector<uint32_t> decodeOrder(const std::string& data) {
    std::vector<uint32_t> order;
    order.reserve(data.size() / 4);
    for (size_t i = 0; i + 4 <= data.size(); i += 4) {
        uint32_t value = 0;
        for (int b = 0; b < 4; ++b) {
            value |= static_cast<uint32_t>(static_cast<unsigned char>(data[i + static_cast<size_t>(b)]))
                     << (8 * b);
        }
        order.push_back(value);
    }
    return order;
}

bool isCorruption(int code) {
    return code == SQLITE_NOTADB || code == SQLITE_CORRUPT;
}

} // namespace

std::unique_ptr<Store> Store::open(const fs::path& file, std::string& error) {
    error.clear();
    std::error_code ec;
    if (file.has_parent_path()) {
        fs::create_directories(file.parent_path(), ec);
    }
    bool setAside = false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::unique_ptr<Store> store(new Store());
        bool corrupt = false;
        if (store->openFile(file, error, corrupt)) {
            store->recreated_ = store->recreated_ || setAside;
            return store;
        }
        store->close();
        if (!corrupt || attempt == 1) {
            return nullptr;
        }
        // Base illisible : mise de côté, puis recréée sans empêcher le démarrage
        fs::path aside = file;
        aside += ".corrompue";
        fs::remove(aside, ec);
        fs::rename(file, aside, ec);
        if (ec) {
            fs::remove(file, ec);
        }
        for (const char* suffix : {"-wal", "-shm"}) {
            fs::path extra = file;
            extra += suffix;
            fs::remove(extra, ec);
        }
        setAside = true;
        error.clear();
    }
    return nullptr;
}

Store::~Store() {
    close();
}

void Store::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool Store::exec(const char* sql) {
    char* message = nullptr;
    const int code = sqlite3_exec(db_, sql, nullptr, nullptr, &message);
    sqlite3_free(message);
    return code == SQLITE_OK;
}

bool Store::openFile(const fs::path& file, std::string& error, bool& corrupt) {
    corrupt = false;
    const std::string path = file.u8string();
    const int code = sqlite3_open_v2(path.c_str(), &db_,
                                     SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE |
                                         SQLITE_OPEN_FULLMUTEX,
                                     nullptr);
    if (code != SQLITE_OK) {
        error = std::string("base impossible a ouvrir : ") +
                (db_ ? sqlite3_errmsg(db_) : sqlite3_errstr(code));
        corrupt = isCorruption(code);
        return false;
    }
    sqlite3_busy_timeout(db_, kBusyTimeoutMs);

    // Une base qui n'est pas une base SQLite répond à la première requête
    {
        Statement check(db_, "PRAGMA quick_check(1)");
        if (!check.ok()) {
            error = std::string("base illisible : ") + sqlite3_errmsg(db_);
            corrupt = isCorruption(sqlite3_errcode(db_));
            return false;
        }
        const int step = check.step();
        if (step != SQLITE_ROW) {
            error = std::string("base illisible : ") + sqlite3_errmsg(db_);
            corrupt = isCorruption(step) || isCorruption(sqlite3_errcode(db_));
            return false;
        }
        check.startRow();
        if (check.text() != "ok") {
            error = "base endommagee";
            corrupt = true;
            return false;
        }
    }
    // WAL : une écriture validée survit à l'arrêt brutal du processus
    if (!exec("PRAGMA journal_mode=WAL") || !exec("PRAGMA synchronous=NORMAL")) {
        error = std::string("reglage de la base impossible : ") + sqlite3_errmsg(db_);
        corrupt = isCorruption(sqlite3_errcode(db_));
        return false;
    }

    int version = 0;
    {
        Statement st(db_, "PRAGMA user_version");
        if (!st.ok() || st.step() != SQLITE_ROW) {
            error = std::string("version de la base illisible : ") + sqlite3_errmsg(db_);
            corrupt = isCorruption(sqlite3_errcode(db_));
            return false;
        }
        st.startRow();
        version = static_cast<int>(st.integer());
    }
    bool hasTables = false;
    {
        Statement st(db_, "SELECT count(*) FROM sqlite_master WHERE type='table'");
        if (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            hasTables = st.integer() > 0;
        }
    }
    if (version == kSchemaVersion) {
        return createSchema(error);
    }
    if (version == 0 && !hasTables) {
        return createSchema(error);
    }
    migrated_ = true;
    return migrate(version, error);
}

bool Store::createSchema(std::string& error) {
    const std::string tracks = trackDefinition();
    const std::string version = "PRAGMA user_version=" + std::to_string(kSchemaVersion);
    if (!exec("BEGIN") || !exec(kMetaDefinition) || !exec(kCoverMissDefinition) ||
        !exec(kCoverJobDefinition) || !exec(tracks.c_str()) || !exec(kResumeDefinition) || !exec(kOrderDefinition) ||
        !exec("CREATE INDEX IF NOT EXISTS tracks_dir ON tracks(key_id, album_dir)") ||
        !exec(version.c_str()) || !exec("COMMIT")) {
        error = std::string("schema impossible a creer : ") + sqlite3_errmsg(db_);
        exec("ROLLBACK");
        return false;
    }
    return true;
}

bool Store::migrate(int fromVersion, std::string& error) {
    // Versions 1 et 2 -> 3 : seules s'ajoutent les tables des pochettes (cache négatif,
    // tâches d'enrichissement) ; l'index et les reprises restent tels quels (pas de nouveau scan)
    if (fromVersion == 1 || fromVersion == 2) {
        const std::string upgraded = "PRAGMA user_version=" + std::to_string(kSchemaVersion);
        if (exec("BEGIN") && exec(kCoverMissDefinition) && exec(kCoverJobDefinition) &&
            exec(upgraded.c_str()) && exec("COMMIT")) {
            return true;
        }
        error = std::string("conversion de la base impossible : ") + sqlite3_errmsg(db_);
        exec("ROLLBACK");
        return false;
    }
    // L'index se reconstruit en relisant la clé ; les reprises se conservent
    // pour les colonnes que l'ancienne table connaissait
    const auto columnsOf = [this](const char* table) {
        std::set<std::string> names;
        Statement st(db_, std::string("PRAGMA table_info(") + table + ")");
        while (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            st.integer();
            names.insert(st.text());
        }
        return names;
    };
    const auto keep = [&](const char* table, const char* definition) {
        const std::set<std::string> old = columnsOf(table);
        if (old.empty()) {
            return exec(definition);
        }
        const std::string oldName = std::string(table) + "_ancienne";
        if (!exec(("ALTER TABLE " + std::string(table) + " RENAME TO " + oldName).c_str()) ||
            !exec(definition)) {
            return false;
        }
        std::string common;
        for (const std::string& column : columnsOf(table)) {
            if (old.count(column)) {
                common += (common.empty() ? "" : ", ") + column;
            }
        }
        bool done = true;
        if (!common.empty()) {
            done = exec(("INSERT OR REPLACE INTO " + std::string(table) + " (" + common +
                         ") SELECT " + common + " FROM " + oldName).c_str());
        }
        return exec(("DROP TABLE " + oldName).c_str()) && done;
    };
    const std::string tracks = trackDefinition();
    const std::string version = "PRAGMA user_version=" + std::to_string(kSchemaVersion);
    bool ok = exec("BEGIN") && exec("DROP TABLE IF EXISTS tracks") && exec(tracks.c_str()) &&
              exec(kMetaDefinition) && exec(kCoverMissDefinition) && exec(kCoverJobDefinition) &&
              keep("resume", kResumeDefinition) &&
              keep("resume_order", kOrderDefinition) &&
              exec("CREATE INDEX IF NOT EXISTS tracks_dir ON tracks(key_id, album_dir)") &&
              exec(version.c_str());
    if (ok) {
        ok = exec("COMMIT");
    }
    if (!ok) {
        error = std::string("conversion de la base impossible : ") + sqlite3_errmsg(db_);
        exec("ROLLBACK");
    }
    return ok;
}

// ---------------------------------------------------------------- index

std::vector<IndexedTrack> Store::loadKey(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<IndexedTrack> tracks;
    Statement st(db_, "SELECT " + trackColumns() + " FROM tracks WHERE key_id=? ORDER BY path");
    if (!st.ok()) {
        return tracks;
    }
    st.bindText(keyId);
    while (st.step() == SQLITE_ROW) {
        st.startRow();
        IndexedTrack track;
        st.text();   // key_id
        track.relPath = st.text();
        track.size = st.integer();
        track.mtime = st.integer();
        track.status = static_cast<TrackStatus>(st.integer());
        track.meta.albumDir = st.text();
        track.raw.duration = st.real();
        track.raw.title = st.text();
        track.raw.artist = st.text();
        track.raw.albumArtist = st.text();
        track.raw.album = st.text();
        track.raw.genre = st.text();
        track.raw.track = static_cast<int>(st.integer());
        track.raw.disc = static_cast<int>(st.integer());
        track.raw.year = static_cast<int>(st.integer());
        track.meta.relPath = track.relPath;
        track.meta.duration = track.raw.duration;
        track.meta.albumArtist = readText(st);
        track.meta.artist = readText(st);
        track.meta.album = readText(st);
        track.meta.title = readText(st);
        track.meta.genre = readText(st);
        track.meta.track = readNumber(st);
        track.meta.disc = readNumber(st);
        track.meta.year = readNumber(st);
        tracks.push_back(std::move(track));
    }
    return tracks;
}

bool Store::upsertTracks(const std::string& keyId, const std::vector<IndexedTrack>& tracks) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::string marks = "?";
    const size_t count = 15 + 3 * (sizeof(kTextFields) / sizeof(kTextFields[0]) +
                                   sizeof(kNumberFields) / sizeof(kNumberFields[0]));
    for (size_t i = 1; i < count; ++i) {
        marks += ",?";
    }
    Statement st(db_, "INSERT OR REPLACE INTO tracks (" + trackColumns() + ") VALUES (" + marks + ")");
    if (!st.ok() || !exec("BEGIN")) {
        return false;
    }
    bool ok = true;
    for (const IndexedTrack& track : tracks) {
        st.reset();
        st.bindText(keyId);
        st.bindText(track.relPath);
        st.bindInt(track.size);
        st.bindInt(track.mtime);
        st.bindInt(static_cast<int>(track.status));
        st.bindText(track.meta.albumDir);
        st.bindReal(track.raw.duration);
        st.bindText(track.raw.title);
        st.bindText(track.raw.artist);
        st.bindText(track.raw.albumArtist);
        st.bindText(track.raw.album);
        st.bindText(track.raw.genre);
        st.bindInt(track.raw.track);
        st.bindInt(track.raw.disc);
        st.bindInt(track.raw.year);
        bindText(st, track.meta.albumArtist);
        bindText(st, track.meta.artist);
        bindText(st, track.meta.album);
        bindText(st, track.meta.title);
        bindText(st, track.meta.genre);
        bindNumber(st, track.meta.track);
        bindNumber(st, track.meta.disc);
        bindNumber(st, track.meta.year);
        if (st.step() != SQLITE_DONE) {
            ok = false;
            break;
        }
    }
    if (!ok) {
        exec("ROLLBACK");
        return false;
    }
    return exec("COMMIT");
}

bool Store::removeTracks(const std::string& keyId, const std::vector<std::string>& relPaths) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "DELETE FROM tracks WHERE key_id=? AND path=?");
    if (!st.ok() || !exec("BEGIN")) {
        return false;
    }
    bool ok = true;
    for (const std::string& path : relPaths) {
        st.reset();
        st.bindText(keyId);
        st.bindText(path);
        if (st.step() != SQLITE_DONE) {
            ok = false;
            break;
        }
    }
    if (!ok) {
        exec("ROLLBACK");
        return false;
    }
    return exec("COMMIT");
}

bool Store::setStatus(const std::string& keyId, const std::string& relPath, TrackStatus status) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "UPDATE tracks SET status=? WHERE key_id=? AND path=?");
    if (!st.ok()) {
        return false;
    }
    st.bindInt(static_cast<int>(status));
    st.bindText(keyId);
    st.bindText(relPath);
    return st.step() == SQLITE_DONE;
}

bool Store::removeKey(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!exec("BEGIN")) {
        return false;
    }
    bool ok = true;
    for (const char* sql : {"DELETE FROM tracks WHERE key_id=?", "DELETE FROM resume WHERE key_id=?",
                            "DELETE FROM resume_order WHERE key_id=?"}) {
        Statement st(db_, sql);
        if (!st.ok()) {
            ok = false;
            break;
        }
        st.bindText(keyId);
        if (st.step() != SQLITE_DONE) {
            ok = false;
            break;
        }
    }
    if (!ok) {
        exec("ROLLBACK");
        return false;
    }
    return exec("COMMIT");
}

// ---------------------------------------------------------------- reprise

bool Store::saveResume(const std::string& keyId, const ResumeState& state, bool withOrder) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!exec("BEGIN")) {
        return false;
    }
    bool ok = false;
    {
        Statement st(db_,
                     "INSERT OR REPLACE INTO resume (key_id, track_path, position, scope_kind, "
                     "scope_value, shuffle, repeat, replaygain, seed, volume, order_pos, "
                     "scope_size, saved_at) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,strftime('%s','now'))");
        if (st.ok()) {
            st.bindText(keyId);
            st.bindText(state.trackPath);
            st.bindReal(state.position);
            st.bindInt(static_cast<int>(state.scopeKind));
            st.bindText(state.scopeValue);
            st.bindInt(state.shuffle);
            st.bindInt(state.repeat);
            st.bindInt(state.replayGain);
            st.bindInt(static_cast<int64_t>(state.seed));
            st.bindInt(state.volume);
            st.bindInt(state.orderPos);
            st.bindInt(state.scopeSize);
            ok = st.step() == SQLITE_DONE;
        }
    }
    if (ok && withOrder) {
        Statement st(db_, "INSERT OR REPLACE INTO resume_order (key_id, data) VALUES (?,?)");
        ok = st.ok();
        if (ok) {
            st.bindText(keyId);
            st.bindBlob(encodeOrder(state.order));
            ok = st.step() == SQLITE_DONE;
        }
    }
    if (!ok) {
        exec("ROLLBACK");
        return false;
    }
    return exec("COMMIT");
}

std::optional<ResumeState> Store::loadResume(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(mutex_);
    ResumeState state;
    {
        Statement st(db_,
                     "SELECT track_path, position, scope_kind, scope_value, shuffle, repeat, "
                     "replaygain, seed, volume, order_pos, scope_size FROM resume WHERE key_id=?");
        if (!st.ok()) {
            return std::nullopt;
        }
        st.bindText(keyId);
        if (st.step() != SQLITE_ROW) {
            return std::nullopt;
        }
        st.startRow();
        state.trackPath = st.text();
        state.position = st.real();
        state.scopeKind = static_cast<ScopeKind>(st.integer());
        state.scopeValue = st.text();
        state.shuffle = static_cast<int>(st.integer());
        state.repeat = static_cast<int>(st.integer());
        state.replayGain = static_cast<int>(st.integer());
        state.seed = static_cast<uint64_t>(st.integer());
        state.volume = static_cast<int>(st.integer());
        state.orderPos = static_cast<uint32_t>(st.integer());
        state.scopeSize = static_cast<uint32_t>(st.integer());
    }
    Statement order(db_, "SELECT data FROM resume_order WHERE key_id=?");
    if (order.ok()) {
        order.bindText(keyId);
        if (order.step() == SQLITE_ROW) {
            order.startRow();
            state.order = decodeOrder(order.blob());
        }
    }
    return state;
}

bool Store::clearResume(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const char* sql : {"DELETE FROM resume WHERE key_id=?", "DELETE FROM resume_order WHERE key_id=?"}) {
        Statement st(db_, sql);
        if (!st.ok()) {
            return false;
        }
        st.bindText(keyId);
        if (st.step() != SQLITE_DONE) {
            return false;
        }
    }
    return true;
}

bool Store::setCoverMiss(const std::string& key, int64_t untilEpochSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "INSERT OR REPLACE INTO cover_miss (key, until) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    st.bindInt(untilEpochSeconds);
    return st.step() == SQLITE_DONE;
}

bool Store::coverMissActive(const std::string& key, int64_t nowEpochSeconds) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "SELECT until FROM cover_miss WHERE key = ?");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    if (st.step() != SQLITE_ROW) {
        return false;
    }
    st.startRow();
    return st.integer() > nowEpochSeconds;
}

bool Store::clearCoverMiss(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "DELETE FROM cover_miss WHERE key = ?");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    return st.step() == SQLITE_DONE;
}

// ---------------------------------------------------------------- enrichissement

namespace {

std::string joinTitles(const std::vector<std::string>& titles) {
    std::string joined;
    for (const std::string& title : titles) {
        joined += (joined.empty() ? "" : "\n") + title;
    }
    return joined;
}

std::vector<std::string> splitTitles(const std::string& joined) {
    std::vector<std::string> titles;
    size_t start = 0;
    while (start <= joined.size() && !joined.empty()) {
        const size_t end = joined.find('\n', start);
        titles.push_back(joined.substr(start, end == std::string::npos ? std::string::npos : end - start));
        if (end == std::string::npos) {
            break;
        }
        start = end + 1;
    }
    return titles;
}

constexpr const char* kCoverJobColumns =
    "id, artist, album, year, track_count, titles, state, cache_name, mb_title, mb_year";

CoverJob readCoverJob(Statement& st) {
    CoverJob job;
    st.startRow();
    job.id = st.text();
    job.artist = st.text();
    job.album = st.text();
    job.year = static_cast<int>(st.integer());
    job.trackCount = static_cast<int>(st.integer());
    job.titles = splitTitles(st.text());
    job.state = static_cast<int>(st.integer());
    job.cacheName = st.text();
    job.mbTitle = st.text();
    job.mbYear = static_cast<int>(st.integer());
    return job;
}

} // namespace

size_t Store::addCoverJobs(const std::vector<CoverJob>& jobs) {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t added = 0;
    if (!exec("BEGIN")) {
        return 0;
    }
    Statement st(db_, "INSERT OR IGNORE INTO cover_jobs (id, artist, album, year, track_count, titles) "
                      "VALUES (?, ?, ?, ?, ?, ?)");
    if (!st.ok()) {
        exec("ROLLBACK");
        return 0;
    }
    for (const CoverJob& job : jobs) {
        st.bindText(job.id);
        st.bindText(job.artist);
        st.bindText(job.album);
        st.bindInt(job.year);
        st.bindInt(job.trackCount);
        st.bindText(joinTitles(job.titles));
        if (st.step() == SQLITE_DONE && sqlite3_changes(db_) > 0) {
            ++added;
        }
        st.reset();
    }
    exec("COMMIT");
    return added;
}

std::vector<CoverJob> Store::pendingCoverJobs(size_t limit) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<CoverJob> jobs;
    std::string sql = std::string("SELECT ") + kCoverJobColumns + " FROM cover_jobs WHERE state=0 ORDER BY rowid";
    if (limit > 0) {
        sql += " LIMIT " + std::to_string(limit);
    }
    Statement st(db_, sql);
    while (st.ok() && st.step() == SQLITE_ROW) {
        jobs.push_back(readCoverJob(st));
    }
    return jobs;
}

bool Store::finishCoverJob(const std::string& id, int state, const std::string& cacheName,
                           const std::string& mbTitle, int mbYear) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "UPDATE cover_jobs SET state=?, cache_name=?, mb_title=?, mb_year=? WHERE id=?");
    if (!st.ok()) {
        return false;
    }
    st.bindInt(state);
    st.bindText(cacheName);
    st.bindText(mbTitle);
    st.bindInt(mbYear);
    st.bindText(id);
    return st.step() == SQLITE_DONE;
}

bool Store::reopenCoverJob(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "UPDATE cover_jobs SET state=0 WHERE id=?");
    if (!st.ok()) {
        return false;
    }
    st.bindText(id);
    return st.step() == SQLITE_DONE;
}

std::optional<CoverJob> Store::coverJob(const std::string& id) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, std::string("SELECT ") + kCoverJobColumns + " FROM cover_jobs WHERE id=?");
    if (!st.ok()) {
        return std::nullopt;
    }
    st.bindText(id);
    if (st.step() != SQLITE_ROW) {
        return std::nullopt;
    }
    return readCoverJob(st);
}

CoverJobCounts Store::coverJobCounts() {
    std::lock_guard<std::mutex> lock(mutex_);
    CoverJobCounts counts;
    Statement st(db_, "SELECT count(*), coalesce(sum(state<>0), 0) FROM cover_jobs");
    if (st.ok() && st.step() == SQLITE_ROW) {
        st.startRow();
        counts.total = static_cast<size_t>(st.integer());
        counts.done = static_cast<size_t>(st.integer());
    }
    return counts;
}

bool Store::setMeta(const std::string& key, const std::string& value) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "INSERT OR REPLACE INTO meta (key, value) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(key);
    st.bindText(value);
    return st.step() == SQLITE_DONE;
}

std::string Store::meta(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "SELECT value FROM meta WHERE key=?");
    if (!st.ok()) {
        return std::string();
    }
    st.bindText(key);
    if (st.step() != SQLITE_ROW) {
        return std::string();
    }
    st.startRow();
    return st.text();
}

bool Store::setLastKey(const std::string& keyId) {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "INSERT OR REPLACE INTO meta (key, value) VALUES ('last_key', ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(keyId);
    return st.step() == SQLITE_DONE;
}

std::string Store::lastKey() {
    std::lock_guard<std::mutex> lock(mutex_);
    Statement st(db_, "SELECT value FROM meta WHERE key='last_key'");
    if (!st.ok() || st.step() != SQLITE_ROW) {
        return std::string();
    }
    st.startRow();
    return st.text();
}

} // namespace cdpusb
