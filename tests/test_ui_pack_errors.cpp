// Pack d'interface (J1) : un cas par erreur, avec le message attendu (EF-JSON-13, EF-LOAD-04/05,
// EF-SIG-06, ENF-SEC-01).
#include "test_check.h"
#include "ui_pack_fixture.h"

#include <miniz.h>

#include <algorithm>
#include <functional>

using namespace uifixture;

namespace {

struct Context {
    fs::path work;
    cdpack::KeyPair keys;
};

// Erreurs de validation d'un dossier modifié par `edit`
std::vector<std::string> treeErrors(const Context& c, const std::string& name,
                                    const std::function<void(const fs::path&)>& edit) {
    const fs::path root = c.work / name;
    makeTree(root);
    edit(root);
    return cdpack::validateTree(root).errors;
}

std::string build(const Context& c, const std::string& name, const cdpack::SecretKey* key) {
    cdpack::BuildOptions options;
    options.version = "3.4.0";
    options.secretKey = key;
    const fs::path root = c.work / name;
    makeTree(root);
    const cdpack::Report report = cdpack::buildPack(root, c.work / (name + ".cdpack"), options);
    CHECK(report.ok());
    return (c.work / (name + ".cdpack")).string();
}

std::vector<std::string> openErrors(const std::string& file, const cdpack::OpenOptions& options) {
    std::vector<std::string> errors;
    const auto pack = cdpack::UiResources::open(file, options, errors);
    CHECK(!pack && !errors.empty());
    return errors;
}

cdpack::OpenOptions with(const cdpack::KeyPair& keys) {
    cdpack::OpenOptions options;
    options.publicKey = keys.publicKey;
    return options;
}

void testTreeErrors(const Context& c) {
    // Dossier et manifeste
    CHECK(anyContains(cdpack::validateTree(c.work / "absent").errors, "dossier source introuvable"));
    CHECK(anyContains(treeErrors(c, "t1", [](const fs::path& r) { fs::remove(r / "manifest.json"); }),
                      "manifest.json : fichier absent"));
    CHECK(anyContains(treeErrors(c, "t2", [](const fs::path& r) { writeText(r / "manifest.json", "{ pas du json"); }),
                      "manifest.json : JSON invalide"));
    CHECK(anyContains(treeErrors(c, "t3", [](const fs::path& r) {
                          writeText(r / "manifest.json", std::string(kManifest).replace(std::string(kManifest).find("\"format\": 1"), 11, "\"format\": 2"));
                      }),
                      "manifest.json : /format = 2 ; attendu : 1"));
    CHECK(anyContains(treeErrors(c, "t4", [](const fs::path& r) {
                          writeText(r / "manifest.json", R"({"format":1,"nom":"x","langues":["fr"],"langue_par_defaut":"en","entrees":{}})");
                      }),
                      "/langue_par_defaut"));
    CHECK(anyContains(treeErrors(c, "t5", [](const fs::path& r) {
                          writeText(r / "manifest.json", R"({"format":1,"nom":"x","langues":["fr"],"langue_par_defaut":"fr","entrees":{"commun":["commun/absent.json"]}})");
                      }),
                      "/entrees/commun/0 = commun/absent.json ; attendu : une ressource présente"));
    CHECK(anyContains(treeErrors(c, "t6", [](const fs::path& r) {
                          writeText(r / "manifest.json", R"({"format":1,"nom":"x","langues":["fr"],"langue_par_defaut":"fr","entrees":{"commun":["../x.json"]}})");
                      }),
                      "chemin logique valide"));
    CHECK(anyContains(treeErrors(c, "t6b", [](const fs::path& r) {
                          writeText(r / "manifest.json", R"({"format":1,"nom":"x","version":"3.4","langues":["fr"],"langue_par_defaut":"fr","entrees":{}})");
                      }),
                      "/version"));
    // Noms réservés au pack
    CHECK(anyContains(treeErrors(c, "t7", [](const fs::path& r) { writeText(r / "index.json", "{}"); }),
                      "nom réservé au pack"));

    // JSON d'un point d'entrée
    CHECK(anyContains(treeErrors(c, "t8", [](const fs::path& r) { writeText(r / "commun/camera.json", "[1,"); }),
                      "commun/camera.json : JSON invalide"));
    // Ressources citées
    CHECK(anyContains(treeErrors(c, "t9", [](const fs::path& r) {
                          writeText(r / "commun/camera.json", R"({"texture": "images/absente.png"})");
                      }),
                      "commun/camera.json : /texture = images/absente.png ; attendu : une ressource présente"));
    CHECK(anyContains(treeErrors(c, "t10", [](const fs::path& r) {
                          writeText(r / "commun/camera.json", R"({"texture": "../dehors.png"})");
                      }),
                      "« .. » interdit"));
    CHECK(anyContains(treeErrors(c, "t11", [](const fs::path& r) {
                          writeText(r / "commun/camera.json", R"({"texture": "/absolu.png"})");
                      }),
                      "chemin absolu"));
    CHECK(anyContains(treeErrors(c, "t12", [](const fs::path& r) {
                          writeText(r / "commun/camera.json", R"({"texture": "images\\t.png"})");
                      }),
                      "« \\ » interdit"));
    // Schéma
    CHECK(anyContains(treeErrors(c, "t13", [](const fs::path& r) {
                          writeText(r / "schemas/commun/camera.schema.json",
                                    R"({"type":"object","required":["champ_deg"],"properties":{"champ_deg":{"type":"string"}}})");
                      }),
                      "commun/camera.json : /champ_deg = 20"));
    CHECK(anyContains(treeErrors(c, "t14", [](const fs::path& r) {
                          writeText(r / "schemas/commun/camera.schema.json", R"({"$ref": "#/definitions/inexistant"})");
                      }),
                      "schéma inutilisable"));
    // Messages
    CHECK(anyContains(treeErrors(c, "t15", [](const fs::path& r) { fs::remove(r / "messages/en.json"); }),
                      "messages/en.json"));
    CHECK(anyContains(treeErrors(c, "t16", [](const fs::path& r) {
                          writeText(r / "messages/en.json", R"({"commun.volume":"VOLUME","cd.pistes":"{n} tracks","cle.en.trop":"x"})");
                      }),
                      "messages/en.json : /cle.en.trop ; attendu : une clé présente dans messages/fr.json"));
    CHECK(anyContains(treeErrors(c, "t17", [](const fs::path& r) {
                          writeText(r / "messages/en.json", R"({"commun.volume":"VOLUME","cd.pistes":"{nombre} tracks"})");
                      }),
                      "les mêmes paramètres"));
    CHECK(anyContains(treeErrors(c, "t18", [](const fs::path& r) {
                          writeText(r / "messages/en.json", R"({"commun.volume":12})");
                      }),
                      "/commun.volume = 12 ; attendu : un texte"));
    // Clé absente d'une langue : repli, avec avertissement et sans erreur
    {
        const fs::path root = c.work / "t19";
        makeTree(root);
        writeText(root / "messages/en.json", R"({"commun.volume":"VOLUME"})");
        const cdpack::Report report = cdpack::validateTree(root);
        CHECK(report.ok() && anyContains(report.warnings, "/cd.pistes absente (repli sur fr)"));
    }
    // Toutes les erreurs d'un coup, pas seulement la première
    CHECK(treeErrors(c, "t20", [](const fs::path& r) {
              writeText(r / "commun/camera.json", R"({"texture": "a.png", "autre": "b.png"})");
          }).size() >= 2);
}

void testPackErrors(const Context& c) {
    // Pack introuvable, fichier qui n'est pas une archive
    CHECK(anyContains(openErrors((c.work / "rien.cdpack").string(), with(c.keys)), "introuvable"));
    writeText(c.work / "faux.cdpack", "ceci n'est pas une archive zip, loin de là, mais assez long pour être lu");
    CHECK(anyContains(openErrors((c.work / "faux.cdpack").string(), with(c.keys)), "archive ZIP illisible"));

    // Pack non signé, signé par une autre clé
    const std::string unsignedPack = build(c, "p_nonsigne", nullptr);
    CHECK(anyContains(openErrors(unsignedPack, with(c.keys)), "pack non signé"));
    cdpack::OpenOptions lenient = with(c.keys);
    lenient.requireSignature = false;
    std::vector<std::string> errors;
    CHECK(cdpack::UiResources::open(unsignedPack, lenient, errors) != nullptr);

    const std::string signedPack = build(c, "p_signe", &c.keys.secretKey);
    const cdpack::KeyPair other = cdpack::generateKeyPair();
    CHECK(anyContains(openErrors(signedPack, with(other)), "signature invalide"));
    CHECK(anyContains(openErrors(signedPack, with(other)), "modifié après sa signature, ou signé par une autre clé"));

    // Version du pack différente de celle du programme (D8)
    cdpack::OpenOptions wrongVersion = with(c.keys);
    wrongVersion.programVersion = "9.9.9";
    CHECK(anyContains(openErrors(signedPack, wrongVersion), "/version = 3.4.0 ; attendu : 9.9.9"));
    cdpack::OpenOptions rightVersion = with(c.keys);
    rightVersion.programVersion = "3.4.0";
    CHECK(cdpack::UiResources::open(signedPack, rightVersion, errors) != nullptr);

    // Commentaire de l'archive modifié : l'empreinte de l'index ne correspond plus
    std::string bytes = readText(signedPack);
    const size_t at = bytes.rfind("cdpack1 sha256:");
    CHECK(at != std::string::npos);
    bytes[at + 20] = bytes[at + 20] == '0' ? '1' : '0';
    writeText(c.work / "p_commentaire.cdpack", bytes);
    CHECK(anyContains(openErrors((c.work / "p_commentaire.cdpack").string(), with(c.keys)),
                      "empreinte de l'index différente"));

    // Ressource altérée après signature : l'index est intact, la ressource est refusée à sa lecture
    bytes = readText(signedPack);
    const size_t image = bytes.find(kPng.substr(20, 40));
    CHECK(image != std::string::npos);   // les images sont stockées sans recompression
    bytes[image + 5] = static_cast<char>(bytes[image + 5] ^ 0x55);
    writeText(c.work / "p_altere.cdpack", bytes);
    std::vector<std::string> openErrors2;
    auto tampered = cdpack::UiResources::open((c.work / "p_altere.cdpack").string(), with(c.keys), openErrors2);
    CHECK(tampered != nullptr);
    if (tampered) {
        cdpack::Bytes data;
        std::string error;
        CHECK(!tampered->bytes("images/t.png", data, error) && error.find("images/t.png") != std::string::npos);
        CHECK(data.empty());
        CHECK(tampered->bytes("commun/camera.json", data, error));   // les autres restent lisibles
    }
}

// Archives fabriquées à la main, pour les entrées dangereuses
void craft(const fs::path& file, const std::string& name, const std::string& content) {
    mz_zip_archive zip;
    mz_zip_zero_struct(&zip);
    CHECK(mz_zip_writer_init_file(&zip, file.string().c_str(), 0) != 0);
    CHECK(mz_zip_writer_add_mem(&zip, name.c_str(), content.data(), content.size(), 6) != 0);
    CHECK(mz_zip_writer_finalize_archive(&zip) != 0);
    mz_zip_writer_end(&zip);
}

void testDangerousEntries(const Context& c) {
    craft(c.work / "d1.cdpack", "../evil.txt", "x");
    CHECK(anyContains(openErrors((c.work / "d1.cdpack").string(), with(c.keys)), "refusée (« .. » interdit)"));
    craft(c.work / "d3.cdpack", "C:/windows.txt", "x");
    CHECK(anyContains(openErrors((c.work / "d3.cdpack").string(), with(c.keys)), "lecteur ou flux interdit"));
    // Bombe : 20 Mo de zéros pour quelques dizaines d'octets
    craft(c.work / "d4.cdpack", "grosse.bin", std::string(20u * 1024 * 1024, '\0'));
    CHECK(anyContains(openErrors((c.work / "d4.cdpack").string(), with(c.keys)), "taux de compression excessif"));
    // Archive sans index
    craft(c.work / "d5.cdpack", "manifest.json", kManifest);
    CHECK(anyContains(openErrors((c.work / "d5.cdpack").string(), with(c.keys)), "index.json absent du pack"));
}

void testPaths() {
    std::string why;
    for (const char* ok : {"a", "a/b.json", "images/textures/m 1.png", "polices/DejaVu.ttf"}) {
        CHECK(cdpack::validLogicalPath(ok, why));
    }
    for (const char* bad : {"", "/a", "a//b", "a/", "a/../b", "..", ".", "a\\b", "C:/a", "a:b", "./a"}) {
        CHECK(!cdpack::validLogicalPath(bad, why));
    }
}

} // namespace

int main() {
    Context c{freshDir("errors"), cdpack::generateKeyPair()};
    testPaths();
    testTreeErrors(c);
    testPackErrors(c);
    testDangerousEntries(c);
    return TEST_RESULT();
}
