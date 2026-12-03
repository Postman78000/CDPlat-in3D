// Installeurs et réglages d'affichage (cahier « Format compact et mode pile », §11) : les valeurs
// que les installeurs acceptent sont celles que le programme lit, le fichier qu'ils écrivent est
// relu à l'identique, une valeur invalide retombe sur le défaut, la priorité des niveaux est
// respectée, et les textes des installeurs déclarent bien options, questions et fichier.
#include "test_check.h"

#include "../core/display_settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace cdp;
namespace fs = std::filesystem;

namespace {

std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

// Fichier tel que l'écrit l'installeur Windows (fin de ligne CRLF) ou Linux (LF)
std::string installerFile(const std::string& screen, const std::string& hand, bool windows) {
    const std::string eol = windows ? "\r\n" : "\n";
    return "# Reglages d'affichage poses par l'installation" + eol + "ecran=" + screen + eol +
           "main=" + hand + eol;
}

} // namespace

int main() {
    const fs::path source = CDP_TEST_SOURCE;
    const fs::path work = fs::temp_directory_path() / "cdplat-test-installer-display";
    fs::remove_all(work);

    // Valeurs que proposent les installeurs : toutes lues, avec leur forme canonique
    const std::vector<std::pair<std::string, ScreenType>> screens = {
        {"4-3", ScreenType::Ratio4x3}, {"16-9", ScreenType::Ratio16x9},
        {"16-10", ScreenType::Ratio16x10}};
    const std::vector<std::pair<std::string, Hand>> hands = {{"droite", Hand::Right},
                                                              {"gauche", Hand::Left}};
    for (const bool windows : {true, false}) {
        for (const auto& [screenText, screen] : screens) {
            for (const auto& [handText, hand] : hands) {
                const fs::path file = work / "conf" / "affichage.conf";
                write(file, installerFile(screenText, handText, windows));
                std::vector<std::string> warnings;
                const PartialDisplaySettings read = loadInstallerFile(file, warnings);
                CHECK(read.found && warnings.empty());
                CHECK(read.screen && *read.screen == screen);
                CHECK(read.hand && *read.hand == hand);
                CHECK(std::string(toString(screen)) == screenText);
                CHECK(std::string(toString(hand)) == handText);
                const DisplaySettings resolved =
                    resolveDisplaySettings({}, {}, {}, read);
                CHECK(resolved.screen == screen && resolved.hand == hand);
                CHECK(resolved.mode() == (screen == ScreenType::Ratio4x3 ? DisplayMode::Simple
                                                                          : DisplayMode::Stack));
            }
        }
    }

    // Valeurs invalides : signalées, ignorées, et le défaut (4-3, droite) s'applique
    {
        const fs::path file = work / "invalid" / "affichage.conf";
        write(file, installerFile("21-9", "ambidextre", true));
        std::vector<std::string> warnings;
        const PartialDisplaySettings read = loadInstallerFile(file, warnings);
        CHECK(!read.screen && !read.hand);
        CHECK(!warnings.empty());
        const DisplaySettings resolved = resolveDisplaySettings({}, {}, {}, read);
        CHECK(resolved.screen == ScreenType::Ratio4x3 && resolved.hand == Hand::Right);
    }
    // Défaut sans fichier : comportement de la version 3.2.x
    {
        std::vector<std::string> warnings;
        const PartialDisplaySettings none = loadInstallerFile(work / "absent" / "affichage.conf", warnings);
        CHECK(!none.found && warnings.empty());
        const DisplaySettings resolved = resolveDisplaySettings({}, {}, {}, none);
        CHECK(resolved.screen == ScreenType::Ratio4x3 && resolved.hand == Hand::Right);
        CHECK(resolved.mode() == DisplayMode::Simple);
    }
    // Priorité : le réglage de l'utilisateur l'emporte sur celui de l'installeur, clé par clé
    {
        PartialDisplaySettings installer;
        installer.found = true;
        installer.screen = ScreenType::Ratio16x9;
        installer.hand = Hand::Left;
        PartialDisplaySettings user;
        user.found = true;
        user.screen = ScreenType::Ratio4x3;
        const DisplaySettings resolved = resolveDisplaySettings({}, {}, user, installer);
        CHECK(resolved.screen == ScreenType::Ratio4x3 && resolved.hand == Hand::Left);
    }

    // Installeur Windows : options, pages, fichier écrit, désinstallation
    const std::string nsh = slurp(source / "installer" / "affichage.nsh");
    const std::string nsi = slurp(source / "installer" / "cdplat-in3d.nsi");
    CHECK(!nsh.empty() && !nsi.empty());
    for (const char* part : {"/ECRAN=", "/MAIN=", "affichage.conf", "ecran=$DisplayScreen",
                             "main=$DisplayHand", "GetSystemMetrics", "\"4-3\"", "\"16-9\"",
                             "\"16-10\"", "\"droite\"", "\"gauche\"", "DisplayScreenPageCreate",
                             "DisplayHandPageCreate", "${Silent}"}) {
        CHECK(contains(nsh, part));
    }
    for (const char* part : {"!include \"affichage.nsh\"",
                             "Page custom DisplayScreenPageCreate DisplayScreenPageLeave",
                             "Page custom DisplayHandPageCreate DisplayHandPageLeave",
                             "Call ReadDisplayOptions", "Call WriteDisplay",
                             "Delete \"$INSTDIR\\affichage.conf\""}) {
        CHECK(contains(nsi, part));
    }
    // L'écran, puis la main, après la page de finition de la façade
    CHECK(nsi.find("FinishPageCreate") < nsi.find("DisplayScreenPageCreate") &&
          nsi.find("DisplayScreenPageCreate") < nsi.find("DisplayHandPageCreate"));
    // La désinstallation laisse affichage.json de l'utilisateur
    CHECK(!contains(nsi, "affichage.json"));

    // Installeur Linux : questions, écriture, purge
    const std::string templates = slurp(source / "installer" / "debian" / "templates");
    const std::string config = slurp(source / "installer" / "debian" / "config");
    const std::string postinst = slurp(source / "installer" / "debian" / "postinst");
    const std::string postrm = slurp(source / "installer" / "debian" / "postrm");
    CHECK(contains(templates, "Template: cdplat-in3d/ecran") &&
          contains(templates, "Template: cdplat-in3d/main"));
    CHECK(contains(templates, "Choices-C: 4-3, 16-9, 16-10") &&
          contains(templates, "Choices-C: droite, gauche"));
    CHECK(contains(config, "db_input high cdplat-in3d/ecran") &&
          contains(config, "db_input high cdplat-in3d/main"));
    CHECK(contains(postinst, "affichage.conf") && contains(postinst, "ecran=%s\\nmain=%s\\n"));
    CHECK(contains(postrm, "affichage.conf"));

    fs::remove_all(work);
    return TEST_RESULT();
}
