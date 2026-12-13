#include "user_db.h"

#include "sqlite_statement.h"

#include <sqlite3.h>

#include <chrono>
#include <mutex>
#include <system_error>

namespace cdp {

namespace fs = std::filesystem;

namespace {

constexpr int kBusyTimeoutMs = 3000;

bool isCorruption(int code) {
    return code == SQLITE_NOTADB || code == SQLITE_CORRUPT;
}

// Les ouvertures (et les mises de côté d'un fichier illisible) ne se chevauchent pas dans le
// processus : le CD, le tuner et le lecteur USB ouvrent la même base au démarrage
std::mutex& openMutex() {
    static std::mutex mutex;
    return mutex;
}

void removeSidecars(const fs::path& file) {
    std::error_code ec;
    for (const char* suffix : {"-wal", "-shm"}) {
        fs::path extra = file;
        extra += suffix;
        fs::remove(extra, ec);
    }
}

} // namespace

std::unique_ptr<UserDb> UserDb::open(const fs::path& file, std::string& error,
                                     const fs::path& legacy) {
    std::lock_guard<std::mutex> lock(openMutex());
    error.clear();
    std::error_code ec;
    if (file.has_parent_path()) {
        fs::create_directories(file.parent_path(), ec);
    }
    // Première ouverture après une mise à jour : l'ancienne base est recopiée, jamais déplacée
    // (elle reste en place si la copie échoue ou si l'on revient à l'ancienne version)
    bool copied = false;
    std::string legacyError;
    if (!legacy.empty() && !fs::exists(file, ec) && fs::exists(legacy, ec)) {
        copied = copyDatabase(legacy, file, legacyError);
    }
    bool setAside = false;
    for (int attempt = 0; attempt < 2; ++attempt) {
        std::unique_ptr<UserDb> db(new UserDb());
        bool corrupt = false;
        if (db->openFile(file, error, corrupt)) {
            db->recreated_ = setAside;
            db->copiedFromLegacy_ = copied && !setAside;
            db->legacyError_ = legacyError;
            return db;
        }
        db->close();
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
        removeSidecars(file);
        setAside = true;
        error.clear();
    }
    return nullptr;
}

UserDb::~UserDb() {
    close();
}

void UserDb::close() {
    if (db_) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

bool UserDb::exec(const char* sql) {
    char* message = nullptr;
    const int code = sqlite3_exec(db_, sql, nullptr, nullptr, &message);
    sqlite3_free(message);
    return code == SQLITE_OK;
}

bool UserDb::copyDatabase(const fs::path& from, const fs::path& to, std::string& error) {
    std::error_code ec;
    fs::path temporary = to;
    temporary += ".import";
    fs::remove(temporary, ec);
    removeSidecars(temporary);
    sqlite3* source = nullptr;
    sqlite3* target = nullptr;
    bool ok = false;
    do {
        const std::string sourcePath = from.u8string();
        const std::string targetPath = temporary.u8string();
        if (sqlite3_open_v2(sourcePath.c_str(), &source, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
            error = std::string("ancienne base illisible : ") +
                    (source ? sqlite3_errmsg(source) : "ouverture impossible");
            break;
        }
        sqlite3_busy_timeout(source, kBusyTimeoutMs);
        if (sqlite3_open_v2(targetPath.c_str(), &target, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                            nullptr) != SQLITE_OK) {
            error = "copie de l'ancienne base impossible";
            break;
        }
        sqlite3_backup* backup = sqlite3_backup_init(target, "main", source, "main");
        if (!backup) {
            error = std::string("copie de l'ancienne base impossible : ") + sqlite3_errmsg(target);
            break;
        }
        sqlite3_backup_step(backup, -1);
        const int finished = sqlite3_backup_finish(backup);
        if (finished != SQLITE_OK) {
            error = std::string("ancienne base illisible : ") + sqlite3_errstr(finished);
            break;
        }
        ok = true;
    } while (false);
    if (target) {
        sqlite3_close(target);
    }
    if (source) {
        sqlite3_close(source);
    }
    if (ok) {
        removeSidecars(temporary);
        fs::rename(temporary, to, ec);
        if (ec) {
            error = "copie de l'ancienne base non terminée : " + ec.message();
            ok = false;
        }
    }
    if (!ok) {
        fs::remove(temporary, ec);
        removeSidecars(temporary);
    }
    return ok;
}

bool UserDb::openFile(const fs::path& file, std::string& error, bool& corrupt) {
    corrupt = false;
    file_ = file;
    const std::string path = file.u8string();
    const int code = sqlite3_open_v2(path.c_str(), &db_,
                                     SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX,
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
        SqlStatement check(db_, "PRAGMA quick_check(1)");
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
    int format = 0;
    {
        SqlStatement st(db_, "PRAGMA user_version");
        if (!st.ok() || st.step() != SQLITE_ROW) {
            error = std::string("version de la base illisible : ") + sqlite3_errmsg(db_);
            corrupt = isCorruption(sqlite3_errcode(db_));
            return false;
        }
        st.startRow();
        format = static_cast<int>(st.integer());
    }
    if (format > kFormatVersion) {
        // Fichier d'une version plus récente : lu si possible, jamais modifié
        sqlite3_close(db_);
        db_ = nullptr;
        if (sqlite3_open_v2(path.c_str(), &db_, SQLITE_OPEN_READONLY | SQLITE_OPEN_FULLMUTEX, nullptr) !=
            SQLITE_OK) {
            error = std::string("base plus récente illisible : ") +
                    (db_ ? sqlite3_errmsg(db_) : "ouverture impossible");
            return false;
        }
        sqlite3_busy_timeout(db_, kBusyTimeoutMs);
        exec("PRAGMA query_only=ON");
        readOnly_ = true;
        return true;
    }
    // WAL : une écriture validée survit à l'arrêt brutal du processus
    if (!exec("PRAGMA journal_mode=WAL") || !exec("PRAGMA synchronous=NORMAL")) {
        error = std::string("reglage de la base impossible : ") + sqlite3_errmsg(db_);
        corrupt = isCorruption(sqlite3_errcode(db_));
        return false;
    }
    bool hasTables = false;
    {
        SqlStatement st(db_, "SELECT count(*) FROM sqlite_master WHERE type='table'");
        if (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            hasTables = st.integer() > 0;
        }
    }
    if (!exec("CREATE TABLE IF NOT EXISTS domaines (name TEXT PRIMARY KEY, version INTEGER NOT NULL)") ||
        !exec("CREATE TABLE IF NOT EXISTS import_log (source TEXT PRIMARY KEY, done_at INTEGER NOT NULL)")) {
        error = std::string("schema impossible a creer : ") + sqlite3_errmsg(db_);
        corrupt = isCorruption(sqlite3_errcode(db_));
        return false;
    }
    // Un fichier neuf porte tout de suite le format courant ; l'ancienne base d'un domaine
    // le reçoit quand son domaine a été converti (`ensureDomain`)
    if (format == 0 && !hasTables) {
        exec("PRAGMA user_version=" + std::to_string(kFormatVersion));
    }
    return true;
}

int UserDb::domainVersion(const std::string& name) {
    SqlStatement st(db_, "SELECT version FROM domaines WHERE name=?");
    if (!st.ok()) {
        return 0;
    }
    st.bindText(name);
    if (st.step() != SQLITE_ROW) {
        return 0;
    }
    st.startRow();
    return static_cast<int>(st.integer());
}

bool UserDb::setDomainVersion(const std::string& name, int version) {
    SqlStatement st(db_, "INSERT OR REPLACE INTO domaines (name, version) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(name);
    st.bindInt(version);
    return st.step() == SQLITE_DONE;
}

UserDb::Schema UserDb::ensureDomain(const Domain& domain, std::string& error) {
    error.clear();
    if (readOnly_) {
        return Schema::Newer;
    }
    const auto fail = [&](const char* what) {
        error = std::string(what) + " (" + domain.name + ") : " + sqlite3_errmsg(db_);
        exec("ROLLBACK");
        return Schema::Failed;
    };
    // Le fichier porte désormais le format courant
    const auto stamp = [this] {
        SqlStatement st(db_, "PRAGMA user_version");
        if (st.ok() && st.step() == SQLITE_ROW) {
            st.startRow();
            if (st.integer() < kFormatVersion) {
                exec("PRAGMA user_version=" + std::to_string(kFormatVersion));
            }
        }
    };
    int stored = domainVersion(domain.name);
    if (stored == 0) {
        const int legacy = domain.legacyVersion ? domain.legacyVersion(*this) : 0;
        if (legacy == 0) {
            if (!exec("BEGIN") || !domain.create(*this) || !setDomainVersion(domain.name, domain.version) ||
                !exec("COMMIT")) {
                return fail("schema impossible a creer");
            }
            stamp();
            return Schema::Created;
        }
        stored = legacy;
    }
    if (stored > domain.version) {
        // Un programme plus récent a écrit ici : on ne touche à rien et on n'écrit plus
        exec("PRAGMA query_only=ON");
        return Schema::Newer;
    }
    if (stored == domain.version) {
        if (!setDomainVersion(domain.name, domain.version)) {
            return fail("version du domaine non inscrite");
        }
        stamp();
        return Schema::Current;
    }
    // Plus ancien (ou schéma inconnu : -1) : copie de sauvegarde, puis conversion
    std::string backupError;
    if (!backup("avant-" + domain.name + "-" + std::to_string(stored), backupError)) {
        error = "sauvegarde avant conversion impossible (" + domain.name + ") : " + backupError;
        return Schema::Failed;
    }
    if (!domain.migrate || !domain.migrate(*this, stored)) {
        return fail("conversion de la base impossible");
    }
    if (!setDomainVersion(domain.name, domain.version)) {
        return fail("version du domaine non inscrite");
    }
    stamp();
    return Schema::Migrated;
}

bool UserDb::imported(const std::string& source) {
    SqlStatement st(db_, "SELECT 1 FROM import_log WHERE source=?");
    if (!st.ok()) {
        return false;
    }
    st.bindText(source);
    return st.step() == SQLITE_ROW;
}

bool UserDb::markImported(const std::string& source) {
    SqlStatement st(db_, "INSERT OR REPLACE INTO import_log (source, done_at) VALUES (?, ?)");
    if (!st.ok()) {
        return false;
    }
    st.bindText(source);
    st.bindInt(std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
                   .count());
    return st.step() == SQLITE_DONE;
}

bool UserDb::backup(const std::string& suffix, std::string& error) {
    error.clear();
    fs::path target = file_;
    target += "." + suffix;
    std::error_code ec;
    fs::remove(target, ec);
    removeSidecars(target);
    sqlite3* copy = nullptr;
    bool ok = false;
    if (sqlite3_open_v2(target.u8string().c_str(), &copy, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                        nullptr) == SQLITE_OK) {
        if (sqlite3_backup* backup = sqlite3_backup_init(copy, "main", db_, "main")) {
            sqlite3_backup_step(backup, -1);
            ok = sqlite3_backup_finish(backup) == SQLITE_OK;
        }
    }
    if (!ok) {
        error = copy ? sqlite3_errmsg(copy) : "ouverture impossible";
    }
    if (copy) {
        sqlite3_close(copy);
    }
    removeSidecars(target);
    if (!ok) {
        fs::remove(target, ec);
    }
    return ok;
}

} // namespace cdp
