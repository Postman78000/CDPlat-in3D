// Empreintes SHA-256 et signature Ed25519 du pack (EF-SIG-01 à EF-SIG-06), avec libsodium.

#include "plugins/common/ui_pack/ui_pack.h"

#include <sodium.h>

#include <cstdio>
#include <fstream>
#include <sstream>

namespace cdpack {

namespace {

void init() {
    static const bool ready = sodium_init() >= 0;
    (void)ready;
}

std::string toHex(const uint8_t* data, size_t size) {
    static const char digits[] = "0123456789abcdef";
    std::string out;
    out.reserve(size * 2);
    for (size_t i = 0; i < size; ++i) {
        out += digits[data[i] >> 4];
        out += digits[data[i] & 15];
    }
    return out;
}

int nibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool readHexFile(const std::filesystem::path& file, uint8_t* out, size_t size, const char* what,
                 std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = file.generic_string() + " : fichier de clé illisible";
        return false;
    }
    std::stringstream buffer;
    buffer << in.rdbuf();
    std::string text = buffer.str();
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    if (text.size() != size * 2) {
        error = file.generic_string() + " : " + what + " invalide ; attendu : " +
                std::to_string(size * 2) + " chiffres hexadécimaux";
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        const int high = nibble(text[2 * i]);
        const int low = nibble(text[2 * i + 1]);
        if (high < 0 || low < 0) {
            error = file.generic_string() + " : " + what + " invalide ; attendu : chiffres hexadécimaux";
            return false;
        }
        out[i] = static_cast<uint8_t>(high * 16 + low);
    }
    return true;
}

} // namespace

std::string sha256Hex(const uint8_t* data, size_t size) {
    init();
    uint8_t hash[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(hash, data, size);
    return toHex(hash, sizeof(hash));
}

KeyPair generateKeyPair() {
    init();
    KeyPair pair;
    crypto_sign_keypair(pair.publicKey.data(), pair.secretKey.data());
    return pair;
}

Signature sign(const Bytes& message, const SecretKey& secretKey) {
    init();
    Signature signature{};
    crypto_sign_detached(signature.data(), nullptr, message.data(), message.size(),
                         secretKey.data());
    return signature;
}

bool verify(const Bytes& message, const Signature& signature, const PublicKey& publicKey) {
    init();
    return crypto_sign_verify_detached(signature.data(), message.data(), message.size(),
                                       publicKey.data()) == 0;
}

bool writeKeyFile(const std::filesystem::path& file, const uint8_t* data, size_t size,
                  std::string& error) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = file.generic_string() + " : écriture impossible";
        return false;
    }
    out << toHex(data, size) << '\n';
    out.close();
    if (!out) {
        error = file.generic_string() + " : écriture impossible";
        return false;
    }
    return true;
}

bool readPublicKey(const std::filesystem::path& file, PublicKey& key, std::string& error) {
    return readHexFile(file, key.data(), key.size(), "clé publique", error);
}

bool readSecretKey(const std::filesystem::path& file, SecretKey& key, std::string& error) {
    return readHexFile(file, key.data(), key.size(), "clé privée", error);
}

} // namespace cdpack
