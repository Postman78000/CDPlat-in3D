// Store SQLite : index, reprise, base illisible, changement de schéma, arrêt brutal
// du processus, accès concurrents.
// Exigences couvertes : EF-SRC-11, EF-SRC-15, EF-PLY-11, ENF-12 (base), ENF-08, EF-COV-11 (tâches),
// EF-DB-02 à 05 (ancien usb.db, sauvegarde avant conversion, base plus récente)

#include "core/platform.h"
#include "core/user_db.h"
#include "test_check.h"
#include "usb_library_support.h"

#include <sqlite3.h>

#include <cstdlib>
#include <cstring>
#include <thread>

using namespace cdpusb;
using namespace usbtest;

namespace {

std::unique_ptr<Store> openStore(const fs::path& file) {
    std::string error;
    auto store = Store::open(file, error);
    if (!store) {
        std::fprintf(stderr, "ouverture impossible : %s\n", error.c_str());
    }
    CHECK(store != nullptr);
    return store;
}

bool sameText(const TextField& a, const TextField& b) {
    return a.value == b.value && a.source == b.source && a.confidence == b.confidence;
}
bool sameNumber(const NumberField& a, const NumberField& b) {
    return a.value == b.value && a.source == b.source && a.confidence == b.confidence;
}
bool same(const IndexedTrack& a, const IndexedTrack& b) {
    return a.relPath == b.relPath && a.size == b.size && a.mtime == b.mtime && a.status == b.status &&
           a.raw == b.raw && a.meta.relPath == b.meta.relPath && a.meta.albumDir == b.meta.albumDir &&
           a.meta.duration == b.meta.duration && sameText(a.meta.albumArtist, b.meta.albumArtist) &&
           sameText(a.meta.artist, b.meta.artist) && sameText(a.meta.album, b.meta.album) &&
           sameText(a.meta.title, b.meta.title) && sameText(a.meta.genre, b.meta.genre) &&
           sameNumber(a.meta.track, b.meta.track) && sameNumber(a.meta.disc, b.meta.disc) &&
           sameNumber(a.meta.year, b.meta.year);
}

ResumeState sampleResume() {
    ResumeState r;
    r.trackPath = "Artiste/Album/03 - Titre.flac";
    r.position = 154.25;
    r.scopeKind = ScopeKind::Album;
    r.scopeValue = "artiste\x1f" "album\x1f" "Artiste/Album";
    r.shuffle = 2;
    r.repeat = 1;
    r.replayGain = 3;
    r.seed = 0xFEDCBA9876543210ULL;
    r.volume = 65;
    r.orderPos = 7;
    r.scopeSize = 10000;
    for (uint32_t i = 0; i < 10000; ++i) {
        r.order.push_back((i * 7919u) % 10000u);
    }
    return r;
}

void testIndex() {
    TempDir dir("store");
    auto store = openStore(dir / "usb.db");
    CHECK(!store->recreated());
    CHECK(!store->migrated());
    CHECK(store->loadKey("K1").empty());

    std::vector<IndexedTrack> tracks;
    for (int i = 1; i <= 3; ++i) {
        tracks.push_back(sampleTrack("Artiste/Album/0" + std::to_string(i) + ".flac", i));
    }
    // Caractères difficiles : guillemets, apostrophe, retour à la ligne, UTF-8, octet non UTF-8
    tracks[1].raw.title = "L'été \"fou\"\nligne 2";
    tracks[1].meta.title.value = tracks[1].raw.title;
    tracks[2].relPath = "Artiste/Album/Caf\xE9.flac";
    tracks[2].meta.relPath = tracks[2].relPath;
    tracks[2].status = TrackStatus::Unreadable;
    CHECK(store->upsertTracks("K1", tracks));
    CHECK(store->upsertTracks("K2", {sampleTrack("Autre/01.mp3", 9)}));

    auto loaded = store->loadKey("K1");
    CHECK(loaded.size() == 3);
    std::sort(loaded.begin(), loaded.end(),
              [](const IndexedTrack& a, const IndexedTrack& b) { return a.relPath < b.relPath; });
    std::sort(tracks.begin(), tracks.end(),
              [](const IndexedTrack& a, const IndexedTrack& b) { return a.relPath < b.relPath; });
    for (size_t i = 0; i < std::min(loaded.size(), tracks.size()); ++i) {
        CHECK(same(loaded[i], tracks[i]));
    }
    CHECK(store->loadKey("K2").size() == 1);              // les clés sont séparées

    // Remplacement d'une ligne
    IndexedTrack changed = sampleTrack("Artiste/Album/01.flac", 1);
    changed.size = 4242;
    changed.meta.title.value = "Nouveau titre";
    CHECK(store->upsertTracks("K1", {changed}));
    loaded = store->loadKey("K1");
    CHECK(loaded.size() == 3);
    bool found = false;
    for (const IndexedTrack& t : loaded) {
        if (t.relPath == changed.relPath) {
            found = true;
            CHECK(t.size == 4242 && t.meta.title.value == "Nouveau titre");
        }
    }
    CHECK(found);

    // État « illisible » et retrait
    CHECK(store->setStatus("K1", "Artiste/Album/01.flac", TrackStatus::Unreadable));
    for (const IndexedTrack& t : store->loadKey("K1")) {
        if (t.relPath == "Artiste/Album/01.flac") {
            CHECK(t.status == TrackStatus::Unreadable);
        }
    }
    CHECK(store->removeTracks("K1", {"Artiste/Album/01.flac", "n'existe pas"}));
    CHECK(store->loadKey("K1").size() == 2);
    CHECK(store->upsertTracks("K1", {}));                  // lot vide
}

void testResume() {
    TempDir dir("resume");
    auto store = openStore(dir / "usb.db");
    CHECK(!store->loadResume("K1").has_value());

    const ResumeState state = sampleResume();
    CHECK(store->saveResume("K1", state));
    auto loaded = store->loadResume("K1");
    CHECK(loaded.has_value());
    if (loaded) {
        CHECK(loaded->trackPath == state.trackPath);
        CHECK(loaded->position == state.position);
        CHECK(loaded->scopeKind == ScopeKind::Album);
        CHECK(loaded->scopeValue == state.scopeValue);
        CHECK(loaded->shuffle == 2 && loaded->repeat == 1 && loaded->replayGain == 3);
        CHECK(loaded->seed == state.seed);
        CHECK(loaded->volume == 65);
        CHECK(loaded->orderPos == 7 && loaded->scopeSize == 10000);
        CHECK(loaded->order == state.order);
    }

    // Enregistrement périodique : l'ordre, lourd, n'est pas réécrit
    ResumeState later = state;
    later.position = 200.0;
    later.order.clear();
    CHECK(store->saveResume("K1", later, false));
    loaded = store->loadResume("K1");
    CHECK(loaded && loaded->position == 200.0 && loaded->order == state.order);

    // Une autre clé n'est pas touchée
    CHECK(!store->loadResume("K2").has_value());
    CHECK(store->saveResume("K2", later));
    CHECK(store->clearResume("K2"));
    CHECK(!store->loadResume("K2").has_value());
    CHECK(store->loadResume("K1").has_value());

    // Dernière clé utilisée
    CHECK(store->lastKey().empty());
    CHECK(store->setLastKey("K1"));
    CHECK(store->setLastKey("K9"));
    CHECK(store->lastKey() == "K9");

    // Retirer une clé efface son index et sa reprise (EF-SRC-15)
    CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));
    CHECK(store->upsertTracks("K3", {sampleTrack("a.mp3", 1)}));
    CHECK(store->removeKey("K1"));
    CHECK(store->loadKey("K1").empty());
    CHECK(!store->loadResume("K1").has_value());
    CHECK(store->loadKey("K3").size() == 1);
}

void testReopen() {
    TempDir dir("reopen");
    {
        auto store = openStore(dir / "usb.db");
        CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1), sampleTrack("b.mp3", 2)}));
        CHECK(store->saveResume("K1", sampleResume()));
        CHECK(store->setLastKey("K1"));
    }
    auto store = openStore(dir / "usb.db");
    CHECK(!store->recreated() && !store->migrated());
    CHECK(store->loadKey("K1").size() == 2);
    CHECK(store->loadResume("K1").has_value());
    CHECK(store->lastKey() == "K1");
}

void testCorrupt() {
    TempDir dir("corrupt");
    // Fichier qui n'est pas une base
    writeFile(dir / "usb.db", std::string(5000, 'x') + "ceci n'est pas une base SQLite");
    {
        auto store = openStore(dir / "usb.db");
        CHECK(store && store->recreated());
        CHECK(fs::exists(dir / "usb.db.corrompue"));
        CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));
        CHECK(store->loadKey("K1").size() == 1);
    }
    // Base valide dont l'en-tête est écrasé
    {
        auto store = openStore(dir / "usb.db");
        CHECK(store && !store->recreated());
        CHECK(store->saveResume("K1", sampleResume()));
    }
    {
        std::fstream file(dir / "usb.db", std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(0);
        file << std::string(100, '\xFF');
    }
    fs::remove(dir / "usb.db-wal");
    fs::remove(dir / "usb.db-shm");
    auto store = openStore(dir / "usb.db");
    CHECK(store && store->recreated());
    CHECK(store->loadKey("K1").empty());
    CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));

    // Fichier vide : une base neuve, sans mise de côté
    TempDir other("empty");
    writeFile(other / "usb.db", "");
    auto fresh = openStore(other / "usb.db");
    CHECK(fresh && !fresh->recreated());

    // Dossier inexistant : créé
    auto nested = openStore(other / "a" / "b" / "usb.db");
    CHECK(nested != nullptr);

    // Impossible à ouvrir : un dossier à la place du fichier
    TempDir blocked("blocked");
    fs::create_directories(blocked / "usb.db");
    std::string error;
    CHECK(Store::open(blocked / "usb.db", error) == nullptr);
    CHECK(!error.empty());
}

void exec(sqlite3* db, const char* sql) {
    char* message = nullptr;
    const int code = sqlite3_exec(db, sql, nullptr, nullptr, &message);
    if (code != SQLITE_OK) {
        std::fprintf(stderr, "SQL : %s\n", message ? message : "?");
        ++g_testFailures;
    }
    sqlite3_free(message);
}

void testMigration() {
    TempDir dir("migration");
    const std::string file = (dir / "usb.db").u8string();
    {
        // Ancien schéma : version inconnue, table de reprise plus pauvre, index incompatible
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(file.c_str(), &db) == SQLITE_OK);
        exec(db, "CREATE TABLE tracks (key TEXT, file TEXT, tags TEXT)");
        exec(db, "INSERT INTO tracks VALUES ('K1', 'a.mp3', 'x')");
        exec(db, "CREATE TABLE resume (key_id TEXT PRIMARY KEY, track_path TEXT, position REAL, volume INTEGER, ancien INTEGER)");
        exec(db, "INSERT INTO resume VALUES ('K1', 'Art/Alb/01.mp3', 42.5, 33, 1)");
        exec(db, "PRAGMA user_version=7");
        sqlite3_close(db);
    }
    auto store = openStore(dir / "usb.db");
    CHECK(store && store->migrated() && !store->recreated());
    CHECK(store->loadKey("K1").empty());                   // l'index se reconstruit
    const auto resume = store->loadResume("K1");           // la reprise est conservée
    CHECK(resume.has_value());
    if (resume) {
        CHECK(resume->trackPath == "Art/Alb/01.mp3");
        CHECK(resume->position == 42.5);
        CHECK(resume->volume == 33);
        CHECK(resume->shuffle == 0);                       // valeurs par défaut
    }
    CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));
    CHECK(store->loadKey("K1").size() == 1);
    store.reset();
    auto again = openStore(dir / "usb.db");
    CHECK(again && !again->migrated());                    // converti une seule fois
    CHECK(again->loadResume("K1").has_value());
}

// Processus enfant : écrit une reprise puis s'arrête sans rien fermer
int crashChild(const char* file) {
    std::string error;
    auto store = Store::open(fs::path(file), error);
    if (!store) {
        return 2;
    }
    ResumeState state = sampleResume();
    state.position = 321.0;
    store->upsertTracks("K1", {sampleTrack("a.mp3", 1), sampleTrack("b.mp3", 2)});
    store->saveResume("K1", state);
    std::fflush(nullptr);
    std::_Exit(0);                                         // ni destructeurs ni fermeture de la base
}

void testCrash(const char* self) {
    TempDir dir("crash");
    const std::string db = (dir / "usb.db").string();
#if CDP_OS_WINDOWS
    // cmd.exe retire les guillemets extérieurs
    const std::string command = std::string("\"\"") + self + "\" --crash \"" + db + "\"\"";
#else
    const std::string command = std::string("\"") + self + "\" --crash \"" + db + "\"";
#endif
    const int code = std::system(command.c_str());
    CHECK(code == 0);
    auto store = openStore(dir / "usb.db");
    const auto resume = store->loadResume("K1");
    CHECK(resume.has_value());
    if (resume) {
        CHECK(resume->position == 321.0);                  // à 5 s près : ici exacte
        CHECK(resume->order.size() == 10000);
    }
    CHECK(store->loadKey("K1").size() == 2);
}

void testConcurrency() {
    TempDir dir("concurrent");
    auto store = openStore(dir / "usb.db");
    std::vector<std::thread> threads;
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&store, t] {
            const std::string key = "K" + std::to_string(t);
            for (int i = 0; i < 25; ++i) {
                std::vector<IndexedTrack> tracks;
                for (int n = 0; n < 8; ++n) {
                    tracks.push_back(sampleTrack("d/" + std::to_string(i) + "-" + std::to_string(n) + ".mp3", n));
                }
                store->upsertTracks(key, tracks);
                ResumeState state = sampleResume();
                state.order.resize(10);
                state.position = i;
                store->saveResume(key, state);
                store->loadKey(key);
                store->loadResume(key);
                store->setLastKey(key);
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    for (int t = 0; t < 4; ++t) {
        const std::string key = "K" + std::to_string(t);
        CHECK(store->loadKey(key).size() == 200);
        const auto resume = store->loadResume(key);
        CHECK(resume && resume->position == 24.0);
    }
}

} // namespace

// Version 2 -> 3 (issue #24) : la table des tâches de pochettes s'ajoute, l'index reste
void testMigrationCoverJobs() {
    TempDir dir("migration3");
    {
        auto store = openStore(dir / "usb.db");
        CHECK(store && store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));
    }
    {
        sqlite3* db = nullptr;
        const std::string file = (dir / "usb.db").u8string();
        CHECK(sqlite3_open(file.c_str(), &db) == SQLITE_OK);
        exec(db, "DROP TABLE cover_jobs");
        exec(db, "DELETE FROM domaines");                  // un fichier d'avant la base unique
        exec(db, "PRAGMA user_version=2");
        sqlite3_close(db);
    }
    auto store = openStore(dir / "usb.db");
    CHECK(store && store->migrated() && !store->recreated());
    CHECK(store->loadKey("K1").size() == 1);                // pas de nouveau scan
    CoverJob job;
    job.id = "k";
    job.artist = "A";
    job.album = "B";
    job.titles = {"un", "deux"};
    CHECK(store->addCoverJobs({job}) == 1);
    CHECK(store->addCoverJobs({job}) == 0);                 // déjà connue
    CHECK(store->coverJobCounts().total == 1 && store->coverJobCounts().done == 0);
    CHECK(store->finishCoverJob("k", CoverJob::Found, "cover_x", "B", 1999));
    const auto read = store->coverJob("k");
    CHECK(read && read->state == CoverJob::Found && read->cacheName == "cover_x" && read->mbYear == 1999);
    CHECK(read && read->titles.size() == 2 && read->titles[1] == "deux");
    CHECK(store->pendingCoverJobs().empty());
    CHECK(store->reopenCoverJob("k") && store->pendingCoverJobs().size() == 1);
}

// Issue #26 : l'ancien usb.db du dossier de cache est recopié dans la base unique, l'index et les
// reprises sont conservés, l'original reste en place
void testLegacyDatabase() {
    TempDir dir("legacy_usb");
    const fs::path legacy = dir / "cache" / "usb.db";
    {
        auto store = openStore(legacy);
        CHECK(store && store->upsertTracks("K1", {sampleTrack("a.mp3", 1), sampleTrack("b.mp3", 2)}));
        ResumeState state = sampleResume();
        state.position = 77.0;
        CHECK(store->saveResume("K1", state));
        CHECK(store->setLastKey("K1"));
        CHECK(store->setCoverMiss("album", 123456));
    }
    {
        // Ce que la version précédente laissait : pas de table des domaines, format 3
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(legacy.u8string().c_str(), &db) == SQLITE_OK);
        exec(db, "DROP TABLE domaines");
        exec(db, "DROP TABLE import_log");
        exec(db, "PRAGMA user_version=3");
        sqlite3_close(db);
    }
    const fs::path file = dir / "data" / "cdplat.db";
    {
        std::string error;
        auto store = Store::open(file, error, legacy);
        CHECK(store && !store->migrated() && !store->recreated() && !store->readOnly());
        CHECK(store->userDb().copiedFromLegacy());
        CHECK(store->loadKey("K1").size() == 2);
        const auto resume = store->loadResume("K1");
        CHECK(resume && resume->position == 77.0);
        CHECK(store->lastKey() == "K1");
        CHECK(store->coverMissActive("album", 100));
    }
    CHECK(fs::exists(legacy));                                  // l'original reste en place
    // Une fois la base unique créée, l'ancien fichier n'est plus relu
    {
        std::string error;
        auto store = Store::open(file, error, legacy);
        CHECK(store && !store->userDb().copiedFromLegacy() && store->loadKey("K1").size() == 2);
    }
    // Ancien format 2 : converti, après une copie de sauvegarde, sans nouveau scan
    const fs::path old2 = dir / "cache2" / "usb.db";
    {
        auto store = openStore(old2);
        CHECK(store && store->upsertTracks("K2", {sampleTrack("c.mp3", 1)}));
    }
    {
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(old2.u8string().c_str(), &db) == SQLITE_OK);
        exec(db, "DROP TABLE cover_jobs");
        exec(db, "DROP TABLE cover_miss");
        exec(db, "DROP TABLE domaines");
        exec(db, "PRAGMA user_version=1");
        sqlite3_close(db);
    }
    const fs::path file2 = dir / "data2" / "cdplat.db";
    std::string error;
    auto store = Store::open(file2, error, old2);
    CHECK(store && store->migrated() && store->loadKey("K2").size() == 1);
    CHECK(fs::exists(fs::path(file2.u8string() + ".avant-usb-1")));   // sauvegarde avant conversion
}

// Une base écrite par une version plus récente se lit, mais ne se modifie pas
void testNewerDatabase() {
    TempDir dir("newer_usb");
    const fs::path file = dir / "cdplat.db";
    {
        auto store = openStore(file);
        CHECK(store && !store->readOnly());
        CHECK(store->upsertTracks("K1", {sampleTrack("a.mp3", 1)}));
        CHECK(store->saveResume("K1", sampleResume()));
    }
    {
        sqlite3* db = nullptr;
        CHECK(sqlite3_open(file.u8string().c_str(), &db) == SQLITE_OK);
        exec(db, "UPDATE domaines SET version=99 WHERE name='usb'");
        sqlite3_close(db);
    }
    auto store = openStore(file);
    CHECK(store && store->readOnly());
    CHECK(store->loadKey("K1").size() == 1 && store->loadResume("K1").has_value());
    CHECK(!store->upsertTracks("K1", {sampleTrack("b.mp3", 2)}));
    CHECK(!store->saveResume("K1", sampleResume()));
    CHECK(store->loadKey("K1").size() == 1);
}

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--crash") == 0) {
        return crashChild(argv[2]);
    }
    testIndex();
    testResume();
    testReopen();
    testCorrupt();
    testMigration();
    testMigrationCoverJobs();
    testLegacyDatabase();
    testNewerDatabase();
    testCrash(argv[0]);
    testConcurrency();
    return TEST_RESULT();
}
