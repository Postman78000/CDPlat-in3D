// Pack d'interface (J1) : à contenu identique, le fichier est identique octet pour octet (EF-PCK-06),
// quel que soit l'emplacement, l'ordre de création et les dates des fichiers source.
#include "test_check.h"
#include "ui_pack_fixture.h"

#include <chrono>

using namespace uifixture;

namespace {

std::string build(const fs::path& source, const fs::path& output, const cdpack::SecretKey* key) {
    cdpack::BuildOptions options;
    options.version = "3.4.0";
    options.secretKey = key;
    const cdpack::Report report = cdpack::buildPack(source, output, options);
    CHECK(report.ok());
    return readText(output);
}

void testReproducible() {
    const fs::path work = freshDir("repro");
    const cdpack::KeyPair keys = cdpack::generateKeyPair();

    makeTree(work / "a/ui");
    const std::string first = build(work / "a/ui", work / "a.cdpack", &keys.secretKey);
    CHECK(first.size() > 100);

    // Même contenu, autre dossier, autres dates
    makeTree(work / "b/ui");
    const auto later = fs::file_time_type::clock::now() + std::chrono::hours(48);
    for (const auto& entry : fs::recursive_directory_iterator(work / "b/ui")) {
        if (entry.is_regular_file()) {
            std::error_code ec;
            fs::last_write_time(entry.path(), later, ec);
        }
    }
    const std::string second = build(work / "b/ui", work / "b.cdpack", &keys.secretKey);
    CHECK(first == second);
    CHECK(cdpack::sha256Hex(reinterpret_cast<const uint8_t*>(first.data()), first.size()) ==
          cdpack::sha256Hex(reinterpret_cast<const uint8_t*>(second.data()), second.size()));
    CHECK(readText(work / "a.cdpack.sha256") == readText(work / "b.cdpack.sha256"));

    // Ordre de création différent
    makeTree(work / "c/ui");
    writeText(work / "c/ui/images/zz.png", "z");
    fs::remove(work / "c/ui/images/zz.png");
    CHECK(build(work / "c/ui", work / "c.cdpack", &keys.secretKey) == first);

    // Un octet de contenu change : le pack change
    writeText(work / "c/ui/polices/LICENSE.txt", "licence modifiee");
    CHECK(build(work / "c/ui", work / "d.cdpack", &keys.secretKey) != first);

    // Pack non signé : aussi reproductible, et différent du pack signé
    const std::string unsignedA = build(work / "a/ui", work / "u1.cdpack", nullptr);
    CHECK(unsignedA == build(work / "b/ui", work / "u2.cdpack", nullptr) && unsignedA != first);

    // La date d'emballage n'apparaît nulle part : la date DOS de chaque entrée est 1980-01-01
    // (octets 12 à 15 de l'en-tête central)
    size_t at = first.find("PK\x01\x02");
    int entries = 0;
    while (at != std::string::npos) {
        CHECK(static_cast<uint8_t>(first[at + 12]) == 0 && static_cast<uint8_t>(first[at + 13]) == 0 &&
              static_cast<uint8_t>(first[at + 14]) == 0x21 && static_cast<uint8_t>(first[at + 15]) == 0);
        ++entries;
        at = first.find("PK\x01\x02", at + 4);
    }
    CHECK(entries >= 8);
}

} // namespace

int main() {
    testReproducible();
    return TEST_RESULT();
}
