// Listes de pays des installeurs, générées depuis la table du programme et dans
// l'ordre de la popup PAYS. Le test échoue si les fichiers ne sont plus à jour ;
//   test_installer_countries --update   les régénère
#include "test_check.h"

#include "radio/band.h"
#include "radio/files.h"
#include "core/platform_paths.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

using namespace webradio;

namespace {

std::vector<Country> ordered() {
    std::vector<Country> all = knownCountries();
    for (Country& country : all) {
        country.stationCount = 1;   // tous listés
    }
    return orderCountries(all);
}

// Installeur Windows : éléments de la liste et validation d'un code
std::string nsis() {
    std::string out =
        "; Généré par tests/test_installer_countries.cpp : ne pas modifier\n"
        "; Pays dans l'ordre de la popup PAYS\n\n"
        "!macro CountryItems COMBO\n";
    for (const Country& c : ordered()) {
        out += "  ${NSD_CB_AddString} ${COMBO} \"" + c.name + " (" + c.code + ")\"\n";
    }
    out += "!macroend\n\n; Libellé du code $0 dans $0 ; vide si le code est inconnu\n"
           "Function CountryLabel\n  Exch $0\n  ${Switch} $0\n";
    for (const Country& c : ordered()) {
        out += "  ${Case} \"" + c.code + "\"\n    StrCpy $0 \"" + c.name + " (" + c.code +
               ")\"\n    ${Break}\n";
    }
    out += "  ${Default}\n    StrCpy $0 \"\"\n  ${EndSwitch}\n  Exch $0\nFunctionEnd\n";
    return out;
}

std::string debianTemplate() {
    std::string codes, names;
    for (const Country& c : ordered()) {
        codes += (codes.empty() ? "" : ", ") + c.code;
        std::string name = c.name;
        names += (names.empty() ? "" : ", ") + name;
    }
    return "Template: cdplat-in3d/radio-pays\n"
           "Type: select\n"
           "Choices-C: " + codes + "\n"
           "Choices: " + names + "\n"
           "Default: FR\n"
           "Description: Pays de prédilection du tuner de web radios :\n"
           " Les stations de ce pays sont proposées au premier lancement. D'autres\n"
           " pays restent accessibles par la touche PAYS.\n";
}

} // namespace

int main(int argc, char* argv[]) {
    const std::filesystem::path root = cdp::pathFromUtf8(CDP_TEST_SOURCE);
    const bool update = argc > 1 && std::string(argv[1]) == "--update";
    const std::pair<const char*, std::string> files[] = {
        {"installer/pays.nsh", nsis()},
        {"installer/debian/templates.pays", debianTemplate()}};
    for (const auto& [name, expected] : files) {
        if (update) {
            CHECK(writeFileAtomic(root / name, expected));
            continue;
        }
        std::string content;
        CHECK(readFile(root / name, content));
        // Fins de ligne indifférentes (git les convertit sous Windows)
        std::string normalized;
        for (const char c : content) {
            if (c != '\r') {
                normalized += c;
            }
        }
        if (normalized != expected) {
            std::fprintf(stderr, "%s n'est plus à jour : test_installer_countries --update\n",
                         name);
            ++g_testFailures;
        }
    }
    const std::vector<Country> list = ordered();
    CHECK(list.size() == knownCountries().size());
    CHECK(list[0].code == "FR" && list[1].code == "US" && list[2].code == "GB");
    for (const Country& c : list) {
        CHECK(c.name.find(',') == std::string::npos);   // séparateur de debconf
    }
    return TEST_RESULT();
}
