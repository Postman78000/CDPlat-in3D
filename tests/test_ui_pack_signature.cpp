// Pack d'interface (J1) : clés, signature Ed25519, clé de développement compilée, secret absent des
// fichiers produits (EF-SIG-01 à EF-SIG-08).
#include "test_check.h"
#include "ui_pack_fixture.h"

#ifdef CDP_UI_PACK_DEV_KEY
#include "ui_pack_pubkey.h"
#endif

#include <algorithm>

using namespace uifixture;

namespace {

void testSignature() {
    const cdpack::KeyPair keys = cdpack::generateKeyPair();
    const cdpack::Bytes message{'a', 'b', 'c'};
    const cdpack::Signature signature = cdpack::sign(message, keys.secretKey);
    CHECK(cdpack::verify(message, signature, keys.publicKey));
    // Message, signature ou clé modifiés
    CHECK(!cdpack::verify(cdpack::Bytes{'a', 'b', 'd'}, signature, keys.publicKey));
    cdpack::Signature bad = signature;
    bad[10] ^= 1;
    CHECK(!cdpack::verify(message, bad, keys.publicKey));
    CHECK(!cdpack::verify(message, signature, cdpack::generateKeyPair().publicKey));
    // Deux paires ne se ressemblent pas
    CHECK(cdpack::generateKeyPair().publicKey != keys.publicKey);
    // Empreinte connue : SHA-256 de « abc »
    CHECK(cdpack::sha256Hex(message) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

void testKeyFiles() {
    const fs::path work = freshDir("sig_files");
    const cdpack::KeyPair keys = cdpack::generateKeyPair();
    std::string error;
    CHECK(cdpack::writeKeyFile(work / "k.key", keys.secretKey.data(), keys.secretKey.size(), error));
    CHECK(cdpack::writeKeyFile(work / "k.pub", keys.publicKey.data(), keys.publicKey.size(), error));
    cdpack::SecretKey secret{};
    cdpack::PublicKey pub{};
    CHECK(cdpack::readSecretKey(work / "k.key", secret, error) && secret == keys.secretKey);
    CHECK(cdpack::readPublicKey(work / "k.pub", pub, error) && pub == keys.publicKey);
    // Erreurs
    CHECK(!cdpack::readPublicKey(work / "absente.pub", pub, error) && error.find("illisible") != std::string::npos);
    CHECK(!cdpack::readPublicKey(work / "k.key", pub, error) && error.find("64 chiffres") != std::string::npos);
    writeText(work / "court.pub", "abcd\n");
    CHECK(!cdpack::readPublicKey(work / "court.pub", pub, error));
    writeText(work / "xx.pub", std::string(64, 'z') + "\n");
    CHECK(!cdpack::readPublicKey(work / "xx.pub", pub, error) && error.find("hexadécimaux") != std::string::npos);
}

void testSecretStaysOut() {
    const fs::path work = freshDir("sig_secret");
    makeTree(work / "ui");
    const cdpack::KeyPair keys = cdpack::generateKeyPair();
    cdpack::BuildOptions options;
    options.version = "3.4.0";
    options.secretKey = &keys.secretKey;
    CHECK(cdpack::buildPack(work / "ui", work / "i.cdpack", options).ok());
    const std::string pack = readText(work / "i.cdpack");
    const std::string secret(reinterpret_cast<const char*>(keys.secretKey.data()), keys.secretKey.size());
    const std::string seed = secret.substr(0, 32);   // la graine suffit à refaire la clé
    CHECK(pack.find(seed) == std::string::npos);
    CHECK(pack.find(secret) == std::string::npos);
    CHECK(readText(work / "i.cdpack.sha256").find("key") == std::string::npos);
}

#ifdef CDP_UI_PACK_DEV_KEY
// La clé de développement produite par le build signe ce que le programme compilé accepte
void testCompiledKey() {
    const fs::path work = freshDir("sig_compiled");
    makeTree(work / "ui");
    cdpack::SecretKey secret{};
    std::string error;
    CHECK(cdpack::readSecretKey(CDP_UI_PACK_DEV_KEY, secret, error));
    cdpack::BuildOptions options;
    options.version = "3.4.0";
    options.secretKey = &secret;
    CHECK(cdpack::buildPack(work / "ui", work / "i.cdpack", options).ok());
    cdpack::OpenOptions open;
    open.publicKey = cdpack::kCompiledPublicKey;
    open.programVersion = "3.4.0";
    std::vector<std::string> errors;
    CHECK(cdpack::UiResources::open(work / "i.cdpack", open, errors) != nullptr);
    // Un pack signé par une autre clé est refusé par ce programme
    const cdpack::KeyPair other = cdpack::generateKeyPair();
    options.secretKey = &other.secretKey;
    CHECK(cdpack::buildPack(work / "ui", work / "autre.cdpack", options).ok());
    CHECK(cdpack::UiResources::open(work / "autre.cdpack", open, errors) == nullptr);
}
#endif

} // namespace

int main() {
    testSignature();
    testKeyFiles();
    testSecretStaysOut();
#ifdef CDP_UI_PACK_DEV_KEY
    testCompiledKey();
#endif
    return TEST_RESULT();
}
