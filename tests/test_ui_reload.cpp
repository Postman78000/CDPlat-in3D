// Rechargement à chaud de l'interface (J6, EF-LOAD-07) : détection d'une modification du dossier
// source, relecture, refus d'une source invalide (l'interface en cours est conservée), numéro de
// génération. Travaille sur une copie de ui/ : le dossier du dépôt n'est jamais modifié
// Exigences couvertes : EF-LOAD-02, EF-LOAD-03, EF-LOAD-07
#include "test_check.h"

#include "core/platform_env.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace {

const fs::path kRoot = CDP_SOURCE_DIR;

std::string slurp(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

void write(const fs::path& file, const std::string& text) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    // Date nettement postérieure : certains systèmes de fichiers n'ont qu'une seconde de résolution
    fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::seconds(5));
}

void setMessage(const fs::path& folder, const std::string& value) {
    nlohmann::json messages = nlohmann::json::parse(slurp(kRoot / "ui" / "messages" / "fr.json"));
    messages["tuner.afficheur.hd"] = value;
    write(folder / "messages" / "fr.json", messages.dump(2));
}

} // namespace

int run() {
    const fs::path work = fs::temp_directory_path() / "cdplat_ui_reload";
    std::error_code ec;
    fs::remove_all(work, ec);
    fs::copy(kRoot / "ui", work, fs::copy_options::recursive);
    cdp::setEnv("CDPLAT_IN3D_UI_SOURCE", work.string().c_str());
    cdp::setEnv("CDPLAT_IN3D_LANG", "fr");

    const std::shared_ptr<cdpack::UiResources> first = cdpack::sharedResources();
    CHECK(first != nullptr);
    if (!first) {
        return 1;
    }
    CHECK(first->isSource());
    CHECK(first->generation() == 1);
    CHECK(cdpack::text("tuner.afficheur.hd") == "HD");
    // Rien n'a changé : pas de rechargement à faire
    CHECK(first->sourceStamp() == first->loadedStamp());

    // Une modification est vue, puis rechargée
    setMessage(work, "HD+");
    CHECK(first->sourceStamp() != first->loadedStamp());
    std::vector<std::string> errors;
    CHECK(cdpack::reloadSharedResources(errors));
    const std::shared_ptr<cdpack::UiResources> second = cdpack::sharedResources();
    CHECK(second && second != first);
    CHECK(second->generation() == 2);
    CHECK(second->sourceStamp() == second->loadedStamp());
    CHECK(cdpack::text("tuner.afficheur.hd") == "HD+");
    CHECK(first->message("tuner.afficheur.hd") == "HD");   // l'ancien service reste cohérent


    // Source invalide : refusée, l'interface en cours reste servie
    write(work / "messages" / "fr.json", "{ pas du json");
    errors.clear();
    CHECK(!cdpack::reloadSharedResources(errors));
    CHECK(!errors.empty());
    CHECK(cdpack::sharedResources() == second);
    CHECK(cdpack::text("tuner.afficheur.hd") == "HD+");
    CHECK(cdpack::sharedResources()->generation() == 2);

    // Réparée : rechargée, génération suivante
    setMessage(work, "HD++");
    errors.clear();
    CHECK(cdpack::reloadSharedResources(errors));
    CHECK(cdpack::sharedResources()->generation() == 3);
    CHECK(cdpack::text("tuner.afficheur.hd") == "HD++");

    // Un fichier ajouté ou supprimé change l'empreinte
    const std::string stamp = cdpack::sharedResources()->loadedStamp();
    write(work / "commun" / "ajout_temporaire.json", "{}");
    CHECK(cdpack::sharedResources()->sourceStamp() != stamp);
    fs::remove(work / "commun" / "ajout_temporaire.json");
    CHECK(cdpack::sharedResources()->sourceStamp() == stamp);

    fs::remove_all(work, ec);
    return TEST_RESULT();
}

int main() {
    try {
        return run();
    } catch (const std::exception& error) {
        std::fprintf(stderr, "exception : %s\n", error.what());
        return 1;
    }
}
