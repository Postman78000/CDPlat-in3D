// Textes de l'interface (J5) : les langues du pack ont les mêmes clés et les mêmes paramètres, la
// langue choisie s'applique avec repli sur le français, les gravures « @clé » existent, et plus aucun
// texte affiché ne reste dans les sources de la 3D, du tuner, du lecteur de CD et de l'USB
// (EF-TXT-01 à EF-TXT-05, EF-TXT-08, EF-TXT-09)
// Exigences couvertes : EF-TXT-01, EF-TXT-02, EF-TXT-03, EF-TXT-04, EF-TXT-05, EF-JSON-04
#include "test_check.h"

#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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

std::multiset<std::string> placeholders(const std::string& text) {
    std::multiset<std::string> out;
    for (size_t at = text.find('{'); at != std::string::npos; at = text.find('{', at + 1)) {
        const size_t end = text.find('}', at);
        if (end == std::string::npos) {
            break;
        }
        out.insert(text.substr(at, end - at + 1));
    }
    return out;
}

void testLanguagesAlign() {
    const nlohmann::json fr = nlohmann::json::parse(slurp(kRoot / "ui/messages/fr.json"));
    const nlohmann::json en = nlohmann::json::parse(slurp(kRoot / "ui/messages/en.json"));
    int count = 0;
    for (auto it = fr.begin(); it != fr.end(); ++it) {
        if (it.key()[0] == '_') {
            continue;
        }
        ++count;
        CHECK(it.value().is_string() && !it.value().get<std::string>().empty());
        CHECK(en.contains(it.key()));
        if (en.contains(it.key())) {
            CHECK(placeholders(en[it.key()].get<std::string>()) == placeholders(it.value().get<std::string>()));
        }
        // Clés hiérarchiques en minuscules (EF-TXT-02)
        for (const unsigned char c : it.key()) {
            CHECK(std::islower(c) || std::isdigit(c) || c == '.' || c == '_');
        }
    }
    CHECK(count > 400);   // 250 pays et les textes des trois appareils
    for (auto it = en.begin(); it != en.end(); ++it) {
        CHECK(it.key()[0] == '_' || fr.contains(it.key()));
    }
    // Noms de pays : une clé par code (EF-TXT-08)
    CHECK(fr.contains("pays.fr") && fr["pays.fr"] == "France" && en["pays.fr"] == "France");
    CHECK(fr["pays.us"] == "États-Unis" && en["pays.us"] == "United States");
}

void testChosenLanguage() {
    std::vector<std::string> errors;
    cdpack::OpenOptions english;
    english.language = "en";
    const auto pack = cdpack::UiResources::open(kRoot / "ui", english, errors);
    CHECK(pack && errors.empty());
    if (!pack) {
        return;
    }
    CHECK(pack->language() == "en");
    CHECK(pack->message("cd.afficheur.muet") == "MUTE");
    CHECK(pack->message("usb.afficheur.pistes.plusieurs", {{"n", "3"}}) == "3 TRACKS");
    CHECK(pack->message("pays.de") == "Germany");

    cdpack::OpenOptions french;
    french.language = "fr";
    const auto base = cdpack::UiResources::open(kRoot / "ui", french, errors);
    CHECK(base && base->message("cd.afficheur.muet") == "MUET");
    CHECK(base->message("pays.de") == "Allemagne");

    // Langue inconnue : repli sur la langue par défaut, avec alerte
    cdpack::OpenOptions unknown;
    unknown.language = "de";
    const auto fallback = cdpack::UiResources::open(kRoot / "ui", unknown, errors);
    CHECK(fallback && fallback->language() == "fr" && !fallback->takeWarnings().empty());

    // Langue du système ou du réglage d'installation : « en-US » -> « en », sans alerte
    cdpack::OpenOptions system;
    system.fallbackLanguages = {"", "en-US"};
    const auto detected = cdpack::UiResources::open(kRoot / "ui", system, errors);
    CHECK(detected && detected->language() == "en");
    if (detected) {
        for (const std::string& warning : detected->takeWarnings()) {
            CHECK(warning.find("repli") == std::string::npos);   // pas d'alerte de langue
        }
    }

    // Les clés du journal manquantes d'une langue se lisent en français, sans alerte supplémentaire
    base->takeWarnings();
    CHECK(base->message("journal.inconnue").find("journal.inconnue") != std::string::npos);
    CHECK(base->takeWarnings().empty());
}

// Gravures « @clé » : chaque clé citée par une mise en page existe
void testEngravings() {
    const nlohmann::json fr = nlohmann::json::parse(slurp(kRoot / "ui/messages/fr.json"));
    const std::regex reference("\"@([a-z_.0-9]+)\"");
    int found = 0;
    for (const char* name : {"tuner/standard", "tuner/compact", "usb/standard", "usb/compact"}) {
        const std::string text = slurp(kRoot / "ui/appareils" / (std::string(name) + ".json"));
        for (auto it = std::sregex_iterator(text.begin(), text.end(), reference); it != std::sregex_iterator(); ++it) {
            ++found;
            CHECK(fr.contains((*it)[1].str()));
        }
    }
    CHECK(found > 30);
    CHECK(cdpack::resolveText("sans arobase") == "sans arobase");
}

// Aucun texte affiché dans le code (EF-TXT-05) : une chaîne de plus de 5 caractères en majuscules
void testNoLiteralLeft() {
    const std::regex shouting("\"[A-Z][A-Z0-9 '.:+-]{5,}\"");
    const std::set<std::string> allowed = {};
    std::vector<fs::path> files;
    for (const char* folder : {"radio/ui", "radio/surface", "plugins/radio_gles", "plugins/radio_web",
                               "plugins/player_champagne_gles", "plugins/player_champagne_web", "usb/ui",
                               "usb/surface", "plugins/usb_gles", "plugins/usb_web"}) {
        for (const auto& entry : fs::recursive_directory_iterator(kRoot / folder)) {
            const std::string ext = entry.path().extension().string();
            if (entry.is_regular_file() && (ext == ".cpp" || ext == ".h")) {
                files.push_back(entry.path());
            }
        }
    }
    CHECK(files.size() > 50);
    for (const fs::path& file : files) {
        const std::string text = slurp(file);
        std::smatch found;
        std::string rest = text;
        while (std::regex_search(rest, found, shouting)) {
            // Les identifiants d'ancrage (CDPLAT_…, variables d'environnement) n'ont pas d'espace ni de tiret
            const std::string literal = found.str();
            if (literal.find(' ') != std::string::npos || literal.find('-') != std::string::npos ||
                literal.find('.') != std::string::npos || literal.find(':') != std::string::npos) {
                std::fprintf(stderr, "  texte resté dans %s : %s\n", file.filename().string().c_str(), literal.c_str());
                CHECK(false);
            }
            rest = found.suffix();
        }
        // Lettres accentuées écrites en octets (« \xC3\x89 ») dans un texte affiché
        const std::regex accented("\\\\xC3\\\\x[89A-Fa-f][0-9A-Fa-f]");
        std::smatch accent;
        if (std::regex_search(text, accent, accented)) {
            std::fprintf(stderr, "  lettre accentuee en dur dans %s\n", file.filename().string().c_str());
            CHECK(false);
        }
    }
}

} // namespace

int main() {
    testLanguagesAlign();
    testChosenLanguage();
    testEngravings();
    testNoLiteralLeft();
    return TEST_RESULT();
}
