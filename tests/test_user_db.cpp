// Base SQLite unique de l'utilisateur (issue #26) : emplacement persistant, création au premier
// lancement, domaines versionnés, sauvegarde avant conversion, base illisible ou plus récente,
// copie d'une ancienne base, journal des imports, accès concurrents. Hors ligne, état isolé
// dans un dossier temporaire.
// Exigences couvertes : EF-DB-01 à 06
#include "test_check.h"

#include "platform.h"
#include "platform_env.h"
#include "platform_paths.h"
#include "sqlite_statement.h"
#include "user_db.h"

#include <sqlite3.h>

#include <atomic>
#include <fstream>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using cdp::UserDb;

namespace {

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& name) : path(fs::temp_directory_path() / ("cdp_test_userdb_" + name)) {
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    fs::path operator/(const std::string& name) const { return path / name; }
};

std::unique_ptr<UserDb> openDb(const fs::path& file, const fs::path& legacy = {}) {
    std::string error;
    auto db = UserDb::open(file, error, legacy);
    if (!db) {
        std::fprintf(stderr, "ouverture : %s\n", error.c_str());
    }
    return db;
}

int userVersion(UserDb& db) {
    cdp::SqlStatement st(db.handle(), "PRAGMA user_version");
    CHECK(st.ok() && st.step() == SQLITE_ROW);
    st.startRow();
    return static_cast<int>(st.integer());
}

int64_t count(UserDb& db, const char* table) {
    cdp::SqlStatement st(db.handle(), std::string("SELECT count(*) FROM ") + table);
    CHECK(st.ok() && st.step() == SQLITE_ROW);
    st.startRow();
    return st.integer();
}

bool hasTable(UserDb& db, const char* table) {
    cdp::SqlStatement st(db.handle(), "SELECT 1 FROM sqlite_master WHERE type='table' AND name=?");
    st.bindText(table);
    return st.step() == SQLITE_ROW;
}

// Domaine d'essai : version 1 = une colonne, version 2 = une colonne de plus
UserDb::Domain demo(int version) {
    UserDb::Domain domain;
    domain.name = "demo";
    domain.version = version;
    domain.create = [version](UserDb& db) {
        return db.exec(version == 1 ? "CREATE TABLE demo (a TEXT)" : "CREATE TABLE demo (a TEXT, b TEXT)");
    };
    domain.migrate = [](UserDb& db, int from) {
        return from == 1 && db.exec("ALTER TABLE demo ADD COLUMN b TEXT DEFAULT 'neuf'");
    };
    return domain;
}

void testPaths() {
    TempDir dir("paths");
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", "");
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", cdp::pathToUtf8(dir / "choisi").c_str());
    CHECK(cdp::dataDir() == dir / "choisi");
    CHECK(fs::is_directory(dir / "choisi"));
    CHECK(cdp::userDbFile() == dir / "choisi" / "cdplat.db");
    CHECK(cdp::coverDir() == dir / "choisi" / "covers" && fs::is_directory(dir / "choisi" / "covers"));
    // Les tests et Android donnent seulement le dossier d'état : la base est dessous
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", "");
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", cdp::pathToUtf8(dir / "etat").c_str());
    CHECK(cdp::dataDir() == dir / "etat" / "data");
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", "");
#if CDP_OS_LINUX
    // Par défaut : un dossier de données, distinct du cache (qui peut être vidé)
    cdp::setEnv("XDG_DATA_HOME", cdp::pathToUtf8(dir / "partage").c_str());
    cdp::setEnv("XDG_CACHE_HOME", cdp::pathToUtf8(dir / "cache").c_str());
    CHECK(cdp::dataDir() == dir / "partage" / "cdplat-in3d");
    CHECK(cdp::dataDir() != cdp::cacheDir());
    cdp::setEnv("XDG_DATA_HOME", "");
    cdp::setEnv("XDG_CACHE_HOME", "");
#endif
}

// Premier lancement : le fichier est créé avec son format, en WAL
void testFirstLaunch() {
    TempDir dir("first");
    const fs::path file = dir / "donnees" / "cdplat.db";
    {
        auto db = openDb(file);
        CHECK(db && fs::exists(file));
        CHECK(db && !db->recreated() && !db->readOnly() && !db->copiedFromLegacy());
        CHECK(db && userVersion(*db) == UserDb::kFormatVersion);
        CHECK(db && hasTable(*db, "domaines") && hasTable(*db, "import_log"));
        cdp::SqlStatement mode(db->handle(), "PRAGMA journal_mode");
        CHECK(mode.step() == SQLITE_ROW);
        mode.startRow();
        CHECK(mode.text() == "wal");
    }
    auto again = openDb(file);
    CHECK(again && !again->recreated() && userVersion(*again) == UserDb::kFormatVersion);
}

void testDomains() {
    TempDir dir("domains");
    const fs::path file = dir / "cdplat.db";
    std::string error;
    {
        auto db = openDb(file);
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Created);
        CHECK(db->exec("INSERT INTO demo (a) VALUES ('un')"));
    }
    {
        auto db = openDb(file);
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Current);
        CHECK(count(*db, "demo") == 1);
    }
    // Mise à jour du programme : conversion sans perte, sauvegarde faite avant
    {
        auto db = openDb(file);
        CHECK(db && db->ensureDomain(demo(2), error) == UserDb::Schema::Migrated);
        CHECK(count(*db, "demo") == 1);
        cdp::SqlStatement st(db->handle(), "SELECT a, b FROM demo");
        CHECK(st.step() == SQLITE_ROW);
        st.startRow();
        CHECK(st.text() == "un" && st.text() == "neuf");
    }
    const fs::path saved = fs::path(file.u8string() + ".avant-demo-1");
    CHECK(fs::exists(saved));
    {
        UserDb::Domain probe;
        auto copy = openDb(saved);
        CHECK(copy && count(*copy, "demo") == 1);
        cdp::SqlStatement columns(copy->handle(), "SELECT count(*) FROM pragma_table_info('demo')");
        CHECK(columns.step() == SQLITE_ROW);
        columns.startRow();
        CHECK(columns.integer() == 1);                      // la sauvegarde est l'état d'avant
    }
    // Retour à une version antérieure : les données du domaine ne sont pas écrasées
    {
        auto db = openDb(file);
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Newer);
        CHECK(count(*db, "demo") == 1);
        CHECK(!db->exec("INSERT INTO demo (a) VALUES ('refuse')"));       // écritures refusées
        CHECK(count(*db, "demo") == 1);
    }
}

void testCorrupt() {
    TempDir dir("corrupt");
    const fs::path file = dir / "cdplat.db";
    {
        std::ofstream out(file, std::ios::binary);
        out << std::string(4096, 'x');
    }
    auto db = openDb(file);
    CHECK(db && db->recreated());
    CHECK(fs::exists(fs::path(file.u8string() + ".corrompue")));
    std::string error;
    CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Created);
    db.reset();
    auto again = openDb(file);
    CHECK(again && !again->recreated());
}

// Base écrite par une version plus récente : lue si possible, jamais modifiée
void testNewerFormat() {
    TempDir dir("newer");
    const fs::path file = dir / "cdplat.db";
    {
        auto db = openDb(file);
        std::string error;
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Created);
        CHECK(db->exec("INSERT INTO demo (a) VALUES ('futur')"));
        CHECK(db->exec("PRAGMA user_version=99"));
    }
    {
        auto db = openDb(file);
        CHECK(db && db->readOnly() && !db->recreated());
        std::string error;
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Newer);
        CHECK(count(*db, "demo") == 1);                                   // elle se lit
        CHECK(!db->exec("INSERT INTO demo (a) VALUES ('non')"));          // elle ne s'écrit pas
    }
    auto db = openDb(file);
    CHECK(db && userVersion(*db) == 99 && count(*db, "demo") == 1);
    CHECK(!fs::exists(fs::path(file.u8string() + ".corrompue")));
}

// Ancienne base d'un domaine : recopiée en un seul morceau, y compris ce qui est encore dans
// son journal WAL ; l'original reste en place
void testLegacyCopy() {
    TempDir dir("legacy");
    const fs::path legacy = dir / "ancien" / "usb.db";
    fs::create_directories(legacy.parent_path());
    sqlite3* old = nullptr;
    CHECK(sqlite3_open(legacy.u8string().c_str(), &old) == SQLITE_OK);
    sqlite3_exec(old, "PRAGMA journal_mode=WAL", nullptr, nullptr, nullptr);
    sqlite3_exec(old, "CREATE TABLE demo (a TEXT)", nullptr, nullptr, nullptr);
    sqlite3_exec(old, "INSERT INTO demo VALUES ('ancien')", nullptr, nullptr, nullptr);
    // la connexion reste ouverte : la ligne n'est peut-être encore que dans le journal
    const fs::path file = dir / "data" / "cdplat.db";
    {
        auto db = openDb(file, legacy);
        CHECK(db && db->copiedFromLegacy() && db->legacyError().empty());
        CHECK(db && hasTable(*db, "demo") && count(*db, "demo") == 1);
        CHECK(db && hasTable(*db, "domaines"));
    }
    sqlite3_close(old);
    CHECK(fs::exists(legacy));
    // Elle n'est pas recopiée une seconde fois, même modifiée entre-temps
    {
        auto db = openDb(file, legacy);
        CHECK(db && !db->copiedFromLegacy());
        CHECK(db->exec("INSERT INTO demo VALUES ('nouveau')"));
    }
    auto db = openDb(file, legacy);
    CHECK(db && count(*db, "demo") == 2);
    // Ancienne base illisible : message, la nouvelle démarre vide, l'ancienne n'est pas touchée
    const fs::path broken = dir / "casse.db";
    {
        std::ofstream out(broken, std::ios::binary);
        out << std::string(2048, 'z');
    }
    auto fresh = openDb(dir / "autre" / "cdplat.db", broken);
    CHECK(fresh && !fresh->copiedFromLegacy() && !fresh->legacyError().empty() && !hasTable(*fresh, "demo"));
    CHECK(fs::exists(broken));
    CHECK(!fs::exists(dir / "autre" / "cdplat.db.import"));
}

void testImportLog() {
    TempDir dir("import");
    const fs::path file = dir / "cdplat.db";
    {
        auto db = openDb(file);
        CHECK(db && !db->imported("cd-json"));
        CHECK(db->markImported("cd-json"));
        CHECK(db->imported("cd-json") && !db->imported("radio"));
    }
    auto db = openDb(file);
    CHECK(db && db->imported("cd-json") && count(*db, "import_log") == 1);
}

// Plusieurs appareils et plusieurs fils : une connexion chacun sur le même fichier
void testConcurrent() {
    TempDir dir("concurrent");
    const fs::path file = dir / "cdplat.db";
    {
        auto db = openDb(file);
        std::string error;
        CHECK(db && db->ensureDomain(demo(1), error) == UserDb::Schema::Created);
    }
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t] {
            auto db = openDb(file);
            if (!db) {
                ++failures;
                return;
            }
            for (int i = 0; i < 100; ++i) {
                const std::string sql = "INSERT INTO demo (a) VALUES ('t" + std::to_string(t) + "-" + std::to_string(i) + "')";
                if (!db->exec(sql)) {
                    ++failures;
                }
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    auto db = openDb(file);
    CHECK(failures == 0 && db && count(*db, "demo") == 400);
}

} // namespace

int main() {
    testPaths();
    testFirstLaunch();
    testDomains();
    testCorrupt();
    testNewerFormat();
    testLegacyCopy();
    testImportLog();
    testConcurrent();
    return TEST_RESULT();
}
