// Briques communes de l'accès en ligne : SHA-1, normalisation et index des pochettes, file
// unique des requêtes. Exigences couvertes : EF-COV-05, EF-COV-06
#include "test_check.h"

#include "core/platform_env.h"
#include "core/platform_paths.h"
#include "plugins/common/online/cover_index.h"
#include "plugins/common/online/request_gate.h"
#include "plugins/common/online/sha1.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

fs::path tempDir(const char* name) {
    const fs::path dir = fs::temp_directory_path() / (std::string("cdp-online-") + name);
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);
    return dir;
}

void testSha1() {
    CHECK(cdp::sha1Hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
    CHECK(cdp::sha1Hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
    CHECK(cdp::sha1Hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") ==
          "84983e441c3bd26ebaae4aa1f95129e5e54670f1");                // deux blocs
    CHECK(cdp::sha1Hex(std::string(1000, 'a')) == "291e9a6c66994949b57ba5e650361e98fc36b1ba");
}

void testNormalize() {
    CHECK(cdp::normalizeForCover("Beyonc\xC3\xA9") == "beyonce");
    CHECK(cdp::normalizeForCover("AC/DC") == "ac dc");
    CHECK(cdp::normalizeForCover("  M\xC3\xB6tley   Cr\xC3\xBC" "e!! ") == "motley crue");
    CHECK(cdp::normalizeForCover("\xC5\x92uvre") == "oeuvre");
    CHECK(cdp::normalizeForCover("Kind of Blue (Remastered)") == "kind of blue remastered");
    CHECK(cdp::normalizeForCover("") == "");
    CHECK(cdp::normalizeForCover("\xFF\xFE") != "x");                  // octets invalides : sans plantage
    CHECK(!cdp::normalizeForCover("a" "\xC3").empty());                  // séquence tronquée : sans plantage
    // Le même album sous des écritures différentes a la même clé
    CHECK(cdp::coverKey("Miles Davis", "Kind of Blue") == cdp::coverKey("miles  davis", "KIND OF BLUE"));
    CHECK(cdp::coverKey("Beyonc\xC3\xA9", "Lemonade") == cdp::coverKey("Beyonce", "lemonade"));
    CHECK(cdp::coverKey("A", "B") != cdp::coverKey("B", "A"));
    CHECK(cdp::coverKey("ab", "c") != cdp::coverKey("a", "bc"));        // le séparateur compte
    CHECK(cdp::coverKey("a", "b").size() == 40);
}

void testIndex() {
    const fs::path dir = tempDir("index");
    const fs::path file = dir / "cdplat.db";
    cdp::CoverIndex index(file);
    const std::string key = cdp::coverKey("Miles Davis", "Kind of Blue");
    CHECK(index.lookup(key).empty());
    CHECK(index.record(key, "cover_1234-abcd"));
    CHECK(index.lookup(key) == "cover_1234-abcd");
    // Un autre objet, comme l'autre lecteur du même programme : même fichier
    cdp::CoverIndex other(file);
    CHECK(other.lookup(key) == "cover_1234-abcd");
    CHECK(other.record(cdp::coverKey("Alice", "Hits"), "cover_rg-9"));
    CHECK(index.lookup(cdp::coverKey("Alice", "Hits")) == "cover_rg-9");
    CHECK(index.lookup(key) == "cover_1234-abcd");                      // l'ancienne entrée reste
    // Remplacement
    CHECK(index.record(key, "cover_rg-77"));
    CHECK(other.lookup(key) == "cover_rg-77");
    // Noms refusés : jamais de chemin
    CHECK(!index.record(key, "../evil"));
    CHECK(!index.record(key, "a/b"));
    CHECK(!index.record(key, ""));
    CHECK(!index.record("", "cover_1"));
    CHECK(index.lookup(key) == "cover_rg-77");
    // Base illisible : mise de côté, l'index repart vide, sans plantage
    cdp::CoverIndex::closeAll();
    {
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << std::string(4096, 'x');
    }
    cdp::CoverIndex broken(file);
    CHECK(broken.lookup(key).empty());
    CHECK(broken.record(key, "cover_ok"));
    CHECK(broken.lookup(key) == "cover_ok");
    CHECK(fs::exists(fs::path(file.string() + ".corrompue")));
    cdp::CoverIndex::closeAll();
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

// Issue #26 : l'ancien cover_index.json est importé une fois, les noms piégés sont ignorés
void testIndexImport() {
    const fs::path dir = tempDir("index_import");
    {
        std::ofstream out(dir / "cover_index.json", std::ios::binary);
        out << "{\"cle-1\": \"cover_rg-1\", \"cle-2\": \"../../etc/passwd\", \"cle-3\": 7, \"cle-4\": \"cover_2\"}";
    }
    const fs::path file = dir / "cdplat.db";
    {
        cdp::CoverIndex index(file);
        CHECK(index.lookup("cle-1") == "cover_rg-1");
        CHECK(index.lookup("cle-4") == "cover_2");
        CHECK(index.lookup("cle-2").empty() && index.lookup("cle-3").empty());
        CHECK(index.record("cle-1", "cover_rg-remplace"));
    }
    cdp::CoverIndex::closeAll();
    // Une seconde ouverture ne relit pas l'ancien fichier : le remplacement reste
    {
        std::ofstream out(dir / "cover_index.json", std::ios::binary | std::ios::trunc);
        out << "{\"cle-1\": \"cover_rg-ancien\", \"cle-5\": \"cover_5\"}";
    }
    cdp::CoverIndex index(file);
    CHECK(index.lookup("cle-1") == "cover_rg-remplace" && index.lookup("cle-5").empty());
    // Le dossier des pochettes de l'application a la base unique ; un autre dossier, la sienne
    CHECK(cdp::coverIndexFile(dir) == dir / "cdplat.db");
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", cdp::pathToUtf8(dir / "donnees").c_str());
    CHECK(cdp::coverIndexFile(cdp::coverDir()) == cdp::userDbFile());
    cdp::setEnv("CDPLAT_IN3D_DATA_DIR", "");
    cdp::CoverIndex::closeAll();
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

void testGate() {
    cdp::RequestGate& gate = cdp::RequestGate::instance();
    gate.setIntervalForTesting(std::chrono::milliseconds(80));
    // Plusieurs fils : les places sont accordées une à une, à l'intervalle au moins
    std::vector<Clock::time_point> times;
    std::mutex mutex;
    std::vector<std::thread> threads;
    const unsigned long before = gate.granted();
    for (int i = 0; i < 4; ++i) {
        threads.emplace_back([&] {
            CHECK(gate.acquire());
            std::lock_guard<std::mutex> lock(mutex);
            times.push_back(Clock::now());
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    CHECK(gate.granted() - before == 4);
    std::sort(times.begin(), times.end());
    for (size_t i = 1; i < times.size(); ++i) {
        const auto gap = std::chrono::duration_cast<std::chrono::milliseconds>(times[i] - times[i - 1]);
        CHECK(gap.count() >= 70);
    }
    // Annulée pendant l'attente : pas de place prise
    std::atomic<bool> cancel{false};
    CHECK(gate.acquire());
    std::thread canceller([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        cancel = true;
    });
    const unsigned long granted = gate.granted();
    CHECK(!gate.acquire(&cancel));
    CHECK(gate.granted() == granted);
    canceller.join();
    gate.setIntervalForTesting(cdp::RequestGate::kInterval);
    CHECK(cdp::RequestGate::kInterval.count() >= 1000);                // une requête par seconde
}

} // namespace

int main() {
    testSha1();
    testNormalize();
    testIndex();
    testIndexImport();
    testGate();
    return TEST_RESULT();
}
