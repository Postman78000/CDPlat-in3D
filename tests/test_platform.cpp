#include "platform.h"
#include "platform_env.h"
#include "platform_paths.h"
#include "plugin_loader.h"
#include "test_check.h"

#include <fstream>
#include <string>

namespace fs = std::filesystem;

int main() {
    const fs::path root = fs::temp_directory_path() / "cdp_test_platform";
    fs::remove_all(root);
    fs::create_directories(root / "from");
    fs::create_directories(root / "to");

    // Aller-retour UTF-8
    const std::string accented = "\xC3\xA9l\xC3\xA9phant.json";
    CHECK(cdp::pathToUtf8(cdp::pathFromUtf8(accented)) == accented);

    // Déplacement : filtre par préfixe, jamais d'écrasement
    std::ofstream(root / "from" / "musicbrainz_a.json") << "a";
    std::ofstream(root / "from" / "musicbrainz_b.json") << "source";
    std::ofstream(root / "from" / "autre.txt") << "x";
    std::ofstream(root / "to" / "musicbrainz_b.json") << "destination";

    CHECK(cdp::moveFiles(root / "from", root / "to", "musicbrainz_") == 1);
    CHECK(fs::exists(root / "to" / "musicbrainz_a.json"));
    CHECK(!fs::exists(root / "from" / "musicbrainz_a.json"));
    CHECK(fs::exists(root / "from" / "musicbrainz_b.json"));
    CHECK(fs::exists(root / "from" / "autre.txt"));
    {
        std::string kept;
        std::ifstream(root / "to" / "musicbrainz_b.json") >> kept;
        CHECK(kept == "destination");
    }
    CHECK(cdp::moveFiles(root / "absent", root / "to") == 0);
    CHECK(cdp::moveFiles(root / "to", root / "to") == 0);

#if CDP_OS_LINUX
    // Cache et migration dans un HOME isolé
    cdp::setEnv("XDG_CACHE_HOME", "");
    cdp::setEnv("HOME", (root / "home").c_str());
    fs::create_directories(root / "home" / ".cache" / "cdplayer");
    std::ofstream(root / "home" / ".cache" / "cdplayer" / "preferred_devices.json") << "{}";
    // Premier lancement : le dossier n'existe pas encore
    CHECK(!fs::exists(root / "home" / ".cache" / "cdplat-in3d"));
    std::string cacheError;
    CHECK(cdp::ensureCacheDir(cacheError) && cacheError.empty());
    CHECK(fs::is_directory(root / "home" / ".cache" / "cdplat-in3d"));
    CHECK(fs::is_empty(root / "home" / ".cache" / "cdplat-in3d"));   // sonde retirée
    // Un fichier à la place du dossier parent : échec signalé
    std::ofstream(root / "obstacle") << "x";
    cdp::setEnv("XDG_CACHE_HOME", (root / "obstacle").c_str());
    CHECK(!cdp::ensureCacheDir(cacheError) && !cacheError.empty());
    cdp::setEnv("XDG_CACHE_HOME", "");
    CHECK(cdp::cacheDir() == root / "home" / ".cache" / "cdplat-in3d");
    cdp::migrateLegacyCaches();
    CHECK(fs::exists(cdp::cacheFile("preferred_devices.json")));
#else
    std::string cacheError;
    CHECK(cdp::ensureCacheDir(cacheError) && cacheError.empty());
    CHECK(fs::is_directory(cdp::cacheDir()));
    CHECK(!fs::exists(cdp::cacheDir() / ".ecriture"));
#endif

    CHECK(!cdp::executableDir().empty());
    CHECK(!cdp::pluginCandidates("x").empty());

    cdp::PluginLibrary library;
    CHECK(!library.open(root / "inexistant.plugin"));
    CHECK(!library.error().empty());
    CHECK(library.symbol("createPlugin") == nullptr);

    std::error_code ec;
    fs::remove_all(root, ec);
    return TEST_RESULT();
}
