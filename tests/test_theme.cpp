// Thèmes de l'interface (cahier §D) : les trois thèmes du pack sont lus, le thème mémorisé est
// restitué, un identifiant inconnu ou un fichier corrompu ramène au thème « classique », et le thème
// choisi pilote la finition et les couleurs de la façade.
#include "test_check.h"

#include "gles_core/theme.h"

#include <filesystem>
#include <fstream>

using namespace cdp3d;
namespace fs = std::filesystem;

namespace {

void writeState(const fs::path& directory, const std::string& text) {
    fs::create_directories(directory);
    std::ofstream(directory / "theme.json", std::ios::binary | std::ios::trunc) << text;
}

} // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / "cdplat_test_theme";
    fs::remove_all(dir);
    setThemeStateDirectory(dir);

    // Trois thèmes au moins, dont le thème de repli
    const std::vector<Theme>& all = themes();
    CHECK(all.size() >= 3);
    bool classic = false, aluminium = false, neon = false;
    for (const Theme& t : all) {
        classic = classic || (t.id == "classique" && t.finish == Finish::Champagne);
        aluminium = aluminium || (t.id == "aluminium" && t.finish == Finish::Silver);
        neon = neon || (t.id == "sombre_neon" && t.finish == Finish::Black && t.hasInk);
    }
    CHECK(classic && aluminium && neon);
    CHECK(themeErrors().empty());

    // Aucun choix : thème classique, comportement historique conservé
    CHECK(activeTheme().id == "classique" && !themeChosen());
    Finish finish = Finish::Mahogany;
    CHECK(!themeFinish(finish) && finish == Finish::Mahogany);
    CHECK(resolveFinish("", dir / "absent.txt") == Finish::Champagne);

    // Choix : appliqué et mémorisé
    std::string error;
    const unsigned before = themeVersion();
    CHECK(setActiveTheme("sombre_neon", error) && error.empty());
    CHECK(themeVersion() == before + 1 && themeChosen() && activeTheme().id == "sombre_neon");
    CHECK(fs::exists(themeStateFile()));
    CHECK(resolveFinish("", dir / "absent.txt") == Finish::Black);
    CHECK(resolveFinish("acajou", dir / "absent.txt") == Finish::Mahogany);   // la variable d'environnement prime
    const FinishStyle neonStyle = finishStyle(Finish::Black);
    CHECK(neonStyle.ink.g > 0.8f && neonStyle.ink.r < 0.1f && neonStyle.buttonTone == 1.35f);
    CHECK(finishStyle(Finish::Silver).ink.r < 0.2f);   // une autre finition garde ses couleurs

    // Après relecture (redémarrage) : le choix est restitué
    reloadThemes();
    CHECK(activeTheme().id == "sombre_neon" && themeChosen());

    // Identifiant inconnu : refus, thème inchangé
    CHECK(!setActiveTheme("inexistant", error) && !error.empty());
    CHECK(activeTheme().id == "sombre_neon");

    // Mémorisation d'un thème qui n'existe plus ou fichier corrompu : repli sur « classique »
    writeState(dir, "{\"theme\": \"disparu\"}");
    reloadThemes();
    CHECK(activeTheme().id == "classique" && !themeChosen() && !themeErrors().empty());
    writeState(dir, "pas du json");
    reloadThemes();
    CHECK(activeTheme().id == "classique" && !themeChosen() && !themeErrors().empty());

    fs::remove_all(dir);
    return TEST_RESULT();
}
