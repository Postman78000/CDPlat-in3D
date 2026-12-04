// Journal traduit (J5, EF-TXT-07, D9) : chaque clé « journal.* » citée par le code existe dans toutes
// les langues, les valeurs techniques restent des paramètres, une clé absente d'une langue se lit en
// français sans alerte, et les messages émis avant l'ouverture du pack restent dans le code
#include "test_check.h"

#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace {

const fs::path kRoot = CDP_SOURCE_DIR;

std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

std::set<std::string> citedKeys() {
    std::set<std::string> keys;
    const std::regex literal("\"(journal[.][a-z_.0-9]+)\"");
    for (const char* folder : {"plugins", "radio", "usb", "main.cpp"}) {
        const fs::path start = kRoot / folder;
        std::vector<fs::path> files;
        if (fs::is_regular_file(start)) {
            files.push_back(start);
        } else {
            for (const auto& entry : fs::recursive_directory_iterator(start)) {
                const std::string ext = entry.path().extension().string();
                if (entry.is_regular_file() && (ext == ".cpp" || ext == ".h")) {
                    files.push_back(entry.path());
                }
            }
        }
        for (const fs::path& file : files) {
            const std::string text = slurp(file);
            for (auto it = std::sregex_iterator(text.begin(), text.end(), literal); it != std::sregex_iterator(); ++it) {
                keys.insert((*it)[1]);
            }
        }
    }
    return keys;
}

void testKeys() {
    const nlohmann::json fr = nlohmann::json::parse(slurp(kRoot / "ui/messages/fr.json"));
    const nlohmann::json en = nlohmann::json::parse(slurp(kRoot / "ui/messages/en.json"));
    const std::set<std::string> cited = citedKeys();
    CHECK(cited.size() >= 15);
    for (const std::string& key : cited) {
        if (!fr.contains(key) || !en.contains(key)) {
            std::fprintf(stderr, "  clé de journal absente : %s\n", key.c_str());
        }
        CHECK(fr.contains(key) && en.contains(key));
    }
    // Aucune clé de journal inutilisée
    for (auto it = fr.begin(); it != fr.end(); ++it) {
        if (it.key().rfind("journal.", 0) == 0) {
            CHECK(cited.count(it.key()) == 1);
        }
    }
    // Les valeurs techniques restent telles quelles dans les deux langues
    CHECK(en["journal.hote.erreur_opengl"].get<std::string>().find("{code}") != std::string::npos);
    CHECK(fr["journal.hote.erreur_opengl"].get<std::string>().find("{code}") != std::string::npos);
}

void testTranslation() {
    std::vector<std::string> errors;
    cdpack::OpenOptions english;
    english.language = "en";
    auto pack = cdpack::UiResources::open(kRoot / "ui", english, errors);
    CHECK(pack != nullptr);
    if (!pack) {
        return;
    }
    cdpack::setSharedResources(std::shared_ptr<cdpack::UiResources>(std::move(pack)));
    const std::string line = cdpack::journalText("journal.hote.erreur_opengl", {{"code", "0x0502"}});
    CHECK(line == "OpenGL error 0x0502");
    CHECK(cdpack::journalText("journal.hote.rendu_lent", {{"mediane", "61"}}).find("61 ms") != std::string::npos);

    cdpack::OpenOptions french;
    french.language = "fr";
    pack = cdpack::UiResources::open(kRoot / "ui", french, errors);
    cdpack::setSharedResources(std::shared_ptr<cdpack::UiResources>(std::move(pack)));
    CHECK(cdpack::journalText("journal.hote.erreur_opengl", {{"code", "0x0502"}}) == "erreur OpenGL 0x0502");
}

// Une clé de journal inconnue ne produit pas d'alerte (pas de boucle), et le texte est la clé
void testMissingKey() {
    std::vector<std::string> errors;
    cdpack::OpenOptions english;
    english.language = "en";
    std::shared_ptr<cdpack::UiResources> pack = cdpack::UiResources::open(kRoot / "ui", english, errors);
    CHECK(pack != nullptr);
    if (!pack) {
        return;
    }
    pack->takeWarnings();
    pack->message("journal.cle.inexistante");
    CHECK(pack->takeWarnings().empty());
}

} // namespace

int main() {
    testKeys();
    testTranslation();
    testMissingKey();
    return TEST_RESULT();
}
