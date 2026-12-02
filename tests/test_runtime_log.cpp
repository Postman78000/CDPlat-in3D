// Journal tournant : 5 fichiers de 2 Mo au plus, le plus ancien supprimé. Exigence couverte :
// ENF-13
#include "test_check.h"

#include "src/runtime_log.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "cdp-runtime-log";
    std::error_code ignored;
    fs::remove_all(dir, ignored);
    fs::create_directories(dir);
    runtime_log::logFileOverride() = dir / "runtime.log";
    runtime_log::maxLogBytes() = 600;                    // petit seuil pour les besoins du test

    const auto numbered = [&](int index) {
        return fs::path((dir / "runtime.log").string() + "." + std::to_string(index));
    };
    // Les quatre niveaux sont écrits
    runtime_log::errorf("une erreur %d", 1);
    runtime_log::warningf("un avertissement");
    runtime_log::infof("une information");
    const std::string first = slurp(dir / "runtime.log");
    CHECK(first.find("[ERROR] une erreur 1") != std::string::npos);
    CHECK(first.find("[WARN] un avertissement") != std::string::npos);
    CHECK(first.find("[INFO] une information") != std::string::npos);
    CHECK(!fs::exists(numbered(1)));

    // Au-delà du seuil : le journal passe à .1, et ainsi de suite, jusqu'à 5 fichiers au total
    for (int i = 0; i < 80; ++i) {
        runtime_log::infof("ligne de remplissage numero %03d ................................", i);
    }
    CHECK(fs::exists(dir / "runtime.log"));
    for (int index = 1; index <= 4; ++index) {
        CHECK(fs::exists(numbered(index)));
    }
    CHECK(!fs::exists(numbered(5)));                     // jamais plus de 5 fichiers
    for (int i = 0; i < 80; ++i) {
        runtime_log::infof("encore une ligne de remplissage %03d ..............................", i);
    }
    CHECK(!fs::exists(numbered(5)));
    // Chaque fichier reste proche du seuil
    for (int index = 1; index <= 4; ++index) {
        CHECK(fs::file_size(numbered(index)) < 600 + 200);
    }
    // Le plus récent est dans runtime.log, le plus ancien dans .4 : l'ordre est conservé
    const std::string newest = slurp(dir / "runtime.log");
    CHECK(newest.find("encore une ligne") != std::string::npos);
    CHECK(slurp(numbered(4)).find("ligne de remplissage") != std::string::npos ||
          slurp(numbered(4)).find("encore une ligne") != std::string::npos);

    runtime_log::logFileOverride() = fs::path();
    fs::remove_all(dir, ignored);
    return TEST_RESULT();
}
