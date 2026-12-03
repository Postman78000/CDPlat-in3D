// Réglages d'affichage : type d'écran et main (cahier « Format compact et mode pile », §5)
#include "test_check.h"

#include "../core/display_settings.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

using namespace cdp;
namespace fs = std::filesystem;

namespace {

void setEnvironment(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    if (value) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

} // namespace

int main() {
    // Valeurs reconnues
    ScreenType screen;
    Hand hand;
    CHECK(parseScreenType("4-3", screen) && screen == ScreenType::Ratio4x3);
    CHECK(parseScreenType("16-9", screen) && screen == ScreenType::Ratio16x9);
    CHECK(parseScreenType(" 16/10 ", screen) && screen == ScreenType::Ratio16x10);
    CHECK(parseScreenType("16:9", screen) && screen == ScreenType::Ratio16x9);
    CHECK(!parseScreenType("21-9", screen) && !parseScreenType("", screen));
    CHECK(parseHand("droite", hand) && hand == Hand::Right);
    CHECK(parseHand("GAUCHE", hand) && hand == Hand::Left);
    CHECK(!parseHand("milieu", hand));
    CHECK(std::string(toString(ScreenType::Ratio16x10)) == "16-10");
    CHECK(std::string(toString(Hand::Left)) == "gauche");

    // Mode déduit du type d'écran (EF-CFG-01)
    const DisplaySettings s43{ScreenType::Ratio4x3, Hand::Right};
    const DisplaySettings s169{ScreenType::Ratio16x9, Hand::Right};
    const DisplaySettings s1610{ScreenType::Ratio16x10, Hand::Left};
    CHECK(s43.mode() == DisplayMode::Simple);
    CHECK(s169.mode() == DisplayMode::Stack);
    CHECK(s1610.mode() == DisplayMode::Stack);

    // Sans aucun réglage : comportement 3.2.x (4/3, droite, mode simple)
    const DisplaySettings defaults = resolveDisplaySettings({}, {}, {}, {});
    CHECK(defaults.screen == ScreenType::Ratio4x3 && defaults.hand == Hand::Right);
    CHECK(defaults.mode() == DisplayMode::Simple);

    // Valeurs invalides : ignorées et signalées (EF-CFG-04)
    std::vector<std::string> warnings;
    PartialDisplaySettings bad = fromText("panoramique", "gauche", "essai", warnings);
    CHECK(!bad.screen && bad.hand && *bad.hand == Hand::Left && warnings.size() == 1);

    // Priorité : option > environnement > utilisateur > installeur, clé par clé (EF-CFG-02)
    const auto make = [](ScreenType s, Hand h) {
        PartialDisplaySettings p;
        p.screen = s;
        p.hand = h;
        p.found = true;
        return p;
    };
    PartialDisplaySettings screenOnly;
    screenOnly.screen = ScreenType::Ratio16x10;
    PartialDisplaySettings handOnly;
    handOnly.hand = Hand::Left;
    const PartialDisplaySettings installer = make(ScreenType::Ratio16x9, Hand::Right);
    DisplaySettings r = resolveDisplaySettings({}, {}, {}, installer);
    CHECK(r.screen == ScreenType::Ratio16x9 && r.hand == Hand::Right);
    r = resolveDisplaySettings({}, {}, handOnly, installer);
    CHECK(r.screen == ScreenType::Ratio16x9 && r.hand == Hand::Left);
    r = resolveDisplaySettings({}, screenOnly, handOnly, installer);
    CHECK(r.screen == ScreenType::Ratio16x10 && r.hand == Hand::Left);
    r = resolveDisplaySettings(make(ScreenType::Ratio4x3, Hand::Right), screenOnly, handOnly,
                               installer);
    CHECK(r.screen == ScreenType::Ratio4x3 && r.hand == Hand::Right);

    // Fichiers, dans un dossier d'état isolé
    const fs::path state = fs::temp_directory_path() / "cdplat-test-affichage";
    fs::remove_all(state);
    fs::create_directories(state);
    setEnvironment("CDPLAT_IN3D_STATE_DIR", state.string().c_str());
    setEnvironment("CDPLAT_IN3D_ECRAN", "");
    setEnvironment("CDPLAT_IN3D_MAIN", "");
    CHECK(displayUserFile() == state / "affichage.json");
    CHECK(displayInstallerFile() == state / "affichage.conf");

    warnings.clear();
    DisplaySettings loaded = loadDisplaySettings("", "", warnings);
    CHECK(loaded.screen == ScreenType::Ratio4x3 && loaded.hand == Hand::Right && warnings.empty());

    write(state / "affichage.conf",
          "# posé par l'installeur\r\necran=16-9\r\nmain = gauche\r\ninconnu=1\r\n");
    loaded = loadDisplaySettings("", "", warnings);
    CHECK(loaded.screen == ScreenType::Ratio16x9 && loaded.hand == Hand::Left && warnings.empty());

    write(state / "affichage.json", "{\"ecran\": \"16-10\"}");
    loaded = loadDisplaySettings("", "", warnings);
    CHECK(loaded.screen == ScreenType::Ratio16x10 && loaded.hand == Hand::Left);

    setEnvironment("CDPLAT_IN3D_ECRAN", "4-3");
    loaded = loadDisplaySettings("", "", warnings);
    CHECK(loaded.screen == ScreenType::Ratio4x3 && loaded.hand == Hand::Left);

    loaded = loadDisplaySettings("16-9", "droite", warnings);
    CHECK(loaded.screen == ScreenType::Ratio16x9 && loaded.hand == Hand::Right);
    setEnvironment("CDPLAT_IN3D_ECRAN", "");

    // Fichiers illisibles ou invalides : démarrage possible (EF-CFG-04)
    write(state / "affichage.json", "{ abime");
    write(state / "affichage.conf", "ecran=panoramique\n");
    warnings.clear();
    loaded = loadDisplaySettings("", "", warnings);
    CHECK(loaded.screen == ScreenType::Ratio4x3 && loaded.hand == Hand::Right);
    CHECK(warnings.size() == 2);

    // Écriture atomique puis relecture
    const fs::path saved = state / "dossier" / "affichage.json";
    const DisplaySettings toSave{ScreenType::Ratio16x10, Hand::Left};
    CHECK(saveUserFile(saved, toSave));
    CHECK(!fs::exists(fs::path(saved).concat(".tmp")));
    warnings.clear();
    const PartialDisplaySettings again = loadUserFile(saved, warnings);
    CHECK(again.found && again.screen == ScreenType::Ratio16x10 && again.hand == Hand::Left);
    CHECK(warnings.empty());

    setEnvironment("CDPLAT_IN3D_STATE_DIR", "");
    fs::remove_all(state);
    return TEST_RESULT();
}
