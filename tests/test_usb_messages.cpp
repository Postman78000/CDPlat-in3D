// Textes du lecteur USB (ENF-14) : fichier usb_messages_fr.json bien formé, chaque clé utilisée
// par le code existe, aucune clé inutile, aucun texte d'afficheur resté dans le code.
// Exigence couverte : ENF-14
#include "test_check.h"

#include "usb/messages/messages.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace fs = std::filesystem;
using namespace cdpusb;

namespace {

std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

const fs::path kRoot = CDP_SOURCE_DIR;

std::vector<fs::path> codeFiles() {
    std::vector<fs::path> files;
    for (const char* folder : {"usb", "plugins/usb_gles", "plugins/usb_web"}) {
        for (const auto& entry : fs::recursive_directory_iterator(kRoot / folder)) {
            const std::string ext = entry.path().extension().string();
            if (entry.is_regular_file() && (ext == ".cpp" || ext == ".h")) {
                files.push_back(entry.path());
            }
        }
    }
    return files;
}

void testFile() {
    const nlohmann::json root = nlohmann::json::parse(slurp(kRoot / "ui/messages/fr.json"), nullptr, false);
    CHECK(root.is_object());
    std::set<std::string> keys;
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key()[0] == '_' || it.key().rfind("usb.", 0) != 0) {
            continue;                                    // les autres zones ont leurs propres tests
        }
        CHECK(it.value().is_string() && !it.value().get<std::string>().empty());
        keys.insert(it.key().substr(4));                 // le code cite les clés sans le préfixe « usb. »
        // Les placeholders sont des {mots} fermés
        const std::string value = it.value().get<std::string>();
        CHECK(std::count(value.begin(), value.end(), '{') == std::count(value.begin(), value.end(), '}'));
        // Les textes de l'afficheur : ASCII (EF-UI-08)
        if (it.key().rfind("usb.afficheur.", 0) == 0 || it.key().rfind("usb.navigation.", 0) == 0 ||
            it.key().rfind("usb.erreur.", 0) == 0) {
            for (const unsigned char c : value) {
                CHECK(c >= 0x20 && c < 0x7F);
            }
        }
    }
    CHECK(keys.size() > 30);

    // Les clés citées dans le code existent, et chaque clé du fichier est citée
    const std::regex literal("\"((?:afficheur|navigation|replaygain|plaque|cle|erreur|pochettes|selecteur)[.][a-z_.0-9]+)\"");
    std::set<std::string> used;
    for (const fs::path& file : codeFiles()) {
        const std::string text = slurp(file);
        for (auto it = std::sregex_iterator(text.begin(), text.end(), literal); it != std::sregex_iterator(); ++it) {
            used.insert((*it)[1]);
        }
    }
    // Les gravures sont citées par la mise en page (« @usb.gravure.… »)
    const std::regex reference("\"@usb[.]([a-z_.0-9]+)\"");
    for (const char* layout : {"ui/appareils/usb/standard.json", "ui/appareils/usb/compact.json",
                               "ui/appareils/usb/portrait.json"}) {
        const std::string text = slurp(kRoot / layout);
        for (auto it = std::sregex_iterator(text.begin(), text.end(), reference); it != std::sregex_iterator(); ++it) {
            used.insert((*it)[1]);
        }
    }
    for (const std::string& key : used) {
        if (!keys.count(key)) {
            std::fprintf(stderr, "  clé absente du fichier : %s\n", key.c_str());
        }
        CHECK(keys.count(key) == 1);
    }
    for (const std::string& key : keys) {
        if (!used.count(key)) {
            std::fprintf(stderr, "  clé inutilisée : %s\n", key.c_str());
        }
        CHECK(used.count(key) == 1);
    }
    // Le programme embarque ces mêmes textes
    resetMessages();
    for (const std::string& key : keys) {
        CHECK(message(key) == root["usb." + key].get<std::string>());
    }
}

// Plus aucun texte d'afficheur dans le code : une chaîne en majuscules de plus de 5 caractères
void testNoLiteralLeft() {
    const std::regex shouting("\"[A-Z][A-Z0-9 '.:+-]{5,}\"");
    for (const char* name : {"usb/surface/usb_lcd.cpp", "usb/ui/usb_controller.cpp", "usb/ui/usb_view.cpp",
                             "usb/audio/audio_engine.cpp", "plugins/usb_gles/render/usb_scene.cpp",
                             "plugins/usb_web/usb_web_model.cpp", "usb/platform/win32/win32_watcher.cpp"}) {
        const std::string text = slurp(kRoot / name);
        std::smatch found;
        if (std::regex_search(text, found, shouting)) {
            std::fprintf(stderr, "  texte resté dans %s : %s\n", name, found.str().c_str());
        }
        CHECK(!std::regex_search(text, found, shouting));
    }
}

void testApi() {
    resetMessages();
    CHECK(message("afficheur.sans_cle") == "INSERER UNE CLE");
    CHECK(message("afficheur.scan.detail", {{"pistes", "412"}, {"albums", "31"}}) == "412 PISTES - 31 ALBUMS");
    CHECK(message("plaque.cle", {{"nom", "MA CLE"}}) == "CLE : MA CLE");
    CHECK(message("afficheur.replaygain", {{"mode", "ALBUM"}, {"inutile", "x"}}) == "RG ALBUM");
    CHECK(message("cle.usb_lettre") == "CLE USB {lettre}");                // argument oublié : visible
    CHECK(message("cle inconnue") == "[usb.cle inconnue]");                // clé absente : visible
    // Une valeur qui contient le marqueur n'est pas réinterprétée
    CHECK(message("plaque.cle", {{"nom", "{nom}"}}) == "CLE : {nom}");
    // Une traduction se charge sans toucher au code
    std::string error;
    CHECK(loadMessages("{\"afficheur.sans_cle\": \"INSERT A KEY\", \"_note\": \"x\"}", error));
    CHECK(message("afficheur.sans_cle") == "INSERT A KEY");
    CHECK(message("afficheur.muet") == "usb.afficheur.muet");               // le reste est à fournir
    // JSON invalide : refusé, les textes courants restent
    CHECK(!loadMessages("pas du json", error) && !error.empty());
    CHECK(!loadMessages("{\"a\": 3}", error));
    CHECK(message("afficheur.sans_cle") == "INSERT A KEY");
    resetMessages();
    CHECK(message("afficheur.sans_cle") == "INSERER UNE CLE");
}

} // namespace

int main() {
    testFile();
    testNoLiteralLeft();
    testApi();
    return TEST_RESULT();
}
