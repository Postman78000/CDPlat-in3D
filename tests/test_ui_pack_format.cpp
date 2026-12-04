// Pack d'interface (J1) : emballage, index, empreintes, lecture, messages et langues, dossier source.
// Exigences couvertes : EF-PCK-01, EF-PCK-03, EF-PCK-04, EF-PCK-05, EF-JSON-01, EF-JSON-03, EF-JSON-11, EF-JSON-12
#include "test_check.h"
#include "ui_pack_fixture.h"

#include <algorithm>

using namespace uifixture;

namespace {

cdpack::OpenOptions optionsFor(const cdpack::KeyPair& keys) {
    cdpack::OpenOptions options;
    options.publicKey = keys.publicKey;
    options.programVersion = "3.4.0";
    return options;
}

void testPack() {
    const fs::path work = freshDir("format");
    makeTree(work / "ui");
    const cdpack::KeyPair keys = cdpack::generateKeyPair();

    cdpack::BuildOptions build;
    build.version = "3.4.0";
    build.secretKey = &keys.secretKey;
    const cdpack::Report report = cdpack::buildPack(work / "ui", work / "interface.cdpack", build);
    CHECK(report.ok());
    CHECK(fs::exists(work / "interface.cdpack") && fs::exists(work / "interface.cdpack.sha256"));

    std::vector<std::string> errors;
    auto pack = cdpack::UiResources::open(work / "interface.cdpack", optionsFor(keys), errors);
    CHECK(pack && errors.empty());
    if (!pack) {
        return;
    }
    CHECK(pack->isPack());
    // La version du pack est celle du programme, écrite à l'emballage (D8)
    CHECK(pack->manifest()["version"] == "3.4.0");

    // Index : chaque ressource avec sa taille et son empreinte, hors index et signature, triées
    std::vector<std::string> paths;
    for (const auto& entry : pack->index()) {
        paths.push_back(entry.path);
        CHECK(entry.sha256.size() == 64);
    }
    CHECK(std::is_sorted(paths.begin(), paths.end()));
    CHECK(std::find(paths.begin(), paths.end(), "images/t.png") != paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "index.json") == paths.end());
    CHECK(std::find(paths.begin(), paths.end(), "signature.ed25519") == paths.end());

    // Contenu
    cdpack::Bytes data;
    std::string error;
    CHECK(pack->bytes("images/t.png", data, error) && std::string(data.begin(), data.end()) == kPng);
    nlohmann::json doc;
    CHECK(pack->json("commun/camera.json", doc, error) && doc["champ_deg"] == 20);
    CHECK(pack->json("commun/camera.json", doc, error));   // depuis le cache
    CHECK(!pack->bytes("images/absente.png", data, error) && error.find("absente") != std::string::npos);
    CHECK(!pack->bytes("../x", data, error) && error.find("refusé") != std::string::npos);
    CHECK(pack->exists("polices/LICENSE.txt") && !pack->exists("polices/autre.txt"));

    // Fichier à côté : empreinte de l'index
    const std::string side = readText(work / "interface.cdpack.sha256");
    CHECK(side.size() == 64 + 2 + 10 + 1 && side.find("  index.json\n") == 64);

    // Messages : langue par défaut, paramètres, langue choisie, repli
    CHECK(pack->language() == "fr");
    CHECK(pack->message("cd.pistes", {{"n", "12"}}) == "12 pistes");
    CHECK(pack->message("inconnue.cle") == "[inconnue.cle]");
    CHECK(!pack->takeWarnings().empty());

    cdpack::OpenOptions english = optionsFor(keys);
    english.language = "en";
    auto en = cdpack::UiResources::open(work / "interface.cdpack", english, errors);
    CHECK(en && en->language() == "en" && en->message("cd.pistes", {{"n", "3"}}) == "3 tracks");

    cdpack::OpenOptions german = optionsFor(keys);
    german.language = "de";
    auto de = cdpack::UiResources::open(work / "interface.cdpack", german, errors);
    CHECK(de && de->language() == "fr");
    CHECK(anyContains(de->takeWarnings(), "absente du pack"));
}

void testSourceFolder() {
    const fs::path work = freshDir("format_source");
    makeTree(work / "ui");
    std::vector<std::string> errors;
    cdpack::OpenOptions options;   // développement : ni signature ni index
    auto source = cdpack::UiResources::open(work / "ui", options, errors);
    CHECK(source && !source->isPack() && errors.empty());
    if (!source) {
        return;
    }
    cdpack::Bytes data;
    std::string error;
    CHECK(source->bytes("images/t.png", data, error) && std::string(data.begin(), data.end()) == kPng);
    CHECK(source->message("commun.volume") == "VOLUME");
    CHECK(source->generation() == 1);
    // Un orphelin est signalé sans empêcher l'ouverture
    writeText(work / "ui/images/orpheline.png", "x");
    const cdpack::Report report = cdpack::validateTree(work / "ui");
    CHECK(report.ok() && anyContains(report.warnings, "images/orpheline.png : ressource orpheline"));
}

void testSchema() {
    const fs::path work = freshDir("format_schema");
    makeTree(work / "ui");
    writeText(work / "ui/schemas/commun/camera.schema.json", R"({
      "$schema": "http://json-schema.org/draft-07/schema#",
      "type": "object",
      "required": ["champ_deg", "texture"],
      "properties": {"champ_deg": {"type": "number", "minimum": 1, "maximum": 90}}
    })");
    CHECK(cdpack::validateTree(work / "ui").ok());
    // Les schémas ne sont pas emballés (EF-PCK-02)
    cdpack::BuildOptions build;
    build.version = "3.4.0";
    CHECK(cdpack::buildPack(work / "ui", work / "i.cdpack", build).ok());
    std::vector<std::string> errors;
    cdpack::OpenOptions options;
    options.requireSignature = false;
    auto pack = cdpack::UiResources::open(work / "i.cdpack", options, errors);
    CHECK(pack && !pack->exists("schemas/commun/camera.schema.json"));

    writeText(work / "ui/commun/camera.json", R"({"champ_deg": 200, "texture": "images/t.png"})");
    const cdpack::Report bad = cdpack::validateTree(work / "ui");
    CHECK(!bad.ok() && anyContains(bad.errors, "commun/camera.json : /champ_deg = 200"));
    // Rien n'est écrit si la validation échoue
    pack.reset();   // Windows : un fichier ouvert ne peut être supprimé
    std::error_code ec;
    fs::remove(work / "i.cdpack", ec);
    CHECK(!cdpack::buildPack(work / "ui", work / "i.cdpack", build).ok() && !fs::exists(work / "i.cdpack"));
}

} // namespace

int main() {
    testPack();
    testSourceFolder();
    testSchema();
    return TEST_RESULT();
}
