// Emballage du dossier source en pack (EF-PCK-03 à EF-PCK-07).
//
// Pack reproductible : entrées triées par chemin, horodatage 1980-01-01, attributs fixes, aucun champ
// variable. miniz écrit l'archive ; les champs variables (date, plate-forme, attributs) sont ensuite
// remplacés par des valeurs fixes dans la mémoire tampon, avant écriture sur disque.

#include "plugins/common/ui_pack/internal.h"

#include <miniz.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <fstream>
#include <regex>

namespace cdpack {

namespace {

constexpr uint16_t kDosTime = 0;
constexpr uint16_t kDosDate = (0 << 9) | (1 << 5) | 1;   // 1980-01-01
constexpr uint16_t kVersionMadeBy = 0x0014;               // MS-DOS, 2.0

uint16_t get16(const Bytes& b, size_t at) { return static_cast<uint16_t>(b[at] | (b[at + 1] << 8)); }
uint32_t get32(const Bytes& b, size_t at) {
    return static_cast<uint32_t>(get16(b, at)) | (static_cast<uint32_t>(get16(b, at + 2)) << 16);
}
void put16(Bytes& b, size_t at, uint16_t v) {
    b[at] = static_cast<uint8_t>(v & 255);
    b[at + 1] = static_cast<uint8_t>(v >> 8);
}
void put32(Bytes& b, size_t at, uint32_t v) {
    put16(b, at, static_cast<uint16_t>(v & 0xFFFF));
    put16(b, at + 2, static_cast<uint16_t>(v >> 16));
}

bool hasExtension(const std::string& text, const char* ext) {
    const size_t n = std::strlen(ext);
    return text.size() >= n &&
           std::equal(ext, ext + n, text.end() - static_cast<std::ptrdiff_t>(n),
                      [](char a, char b) { return a == static_cast<char>(std::tolower(static_cast<unsigned char>(b))); });
}

// Images et polices sont déjà compressées : stockées telles quelles
bool stored(const std::string& path) {
    return hasExtension(path, ".png") || hasExtension(path, ".webp") || hasExtension(path, ".ttf");
}

// Remplace dates, plate-forme et attributs par des valeurs fixes. L'archive n'a ni commentaire ni
// ZIP64 à ce stade : l'enregistrement de fin de répertoire occupe les 22 derniers octets
bool normalize(Bytes& zip, std::string& error) {
    if (zip.size() < 22 || get32(zip, zip.size() - 22) != 0x06054b50) {
        error = "archive ZIP inattendue (fin de répertoire introuvable)";
        return false;
    }
    const size_t eocd = zip.size() - 22;
    const uint16_t count = get16(zip, eocd + 10);
    size_t at = get32(zip, eocd + 16);
    for (uint16_t i = 0; i < count; ++i) {
        if (at + 46 > zip.size() || get32(zip, at) != 0x02014b50) {
            error = "archive ZIP inattendue (répertoire central)";
            return false;
        }
        const size_t local = get32(zip, at + 42);
        put16(zip, at + 4, kVersionMadeBy);
        put16(zip, at + 12, kDosTime);
        put16(zip, at + 14, kDosDate);
        put32(zip, at + 38, 0);
        if (local + 30 > zip.size() || get32(zip, local) != 0x04034b50) {
            error = "archive ZIP inattendue (en-tête local)";
            return false;
        }
        put16(zip, local + 10, kDosTime);
        put16(zip, local + 12, kDosDate);
        at += 46u + get16(zip, at + 28) + get16(zip, at + 30) + get16(zip, at + 32);
    }
    return true;
}

struct Entry {
    std::string path;
    Bytes data;
    bool compress{true};
};

} // namespace

Report buildPack(const std::filesystem::path& source, const std::filesystem::path& output,
                 const BuildOptions& options) {
    Report report = validateTree(source);
    static const std::regex semver("^[0-9]+\\.[0-9]+\\.[0-9]+$");
    if (!std::regex_match(options.version, semver)) {
        report.errors.push_back(detail::issue("--version", "", options.version, "x.y.z"));
    }
    if (!report.ok()) {
        return report;
    }

    const std::vector<detail::SourceFile> files = detail::listSource(source, report.errors);
    std::vector<Entry> entries;
    std::string error;
    nlohmann::json index = {{"format", kFormat}, {"entrees", nlohmann::json::array()}};
    for (const auto& file : files) {
        Entry entry;
        entry.path = file.path;
        entry.compress = !stored(file.path);
        if (!detail::readFile(file.absolute, entry.data, error)) {
            report.errors.push_back(error);
            return report;
        }
        if (file.path == kManifestName) {
            // La version du pack est celle du programme (D8) : écrite ici, jamais à la main
            nlohmann::json manifest = nlohmann::json::parse(entry.data.begin(), entry.data.end());
            manifest["version"] = options.version;
            const std::string text = manifest.dump(2) + "\n";
            entry.data.assign(text.begin(), text.end());
        }
        index["entrees"].push_back({{"chemin", entry.path},
                                    {"sha256", sha256Hex(entry.data)},
                                    {"taille", entry.data.size()}});
        entries.push_back(std::move(entry));
    }
    const std::string indexText = index.dump(2) + "\n";
    const Bytes indexBytes(indexText.begin(), indexText.end());
    const std::string indexHash = sha256Hex(indexBytes);

    mz_zip_archive zip;
    mz_zip_zero_struct(&zip);
    if (!mz_zip_writer_init_heap(&zip, 0, 1 << 20)) {
        report.errors.push_back("emballage impossible : mémoire insuffisante");
        return report;
    }
    const auto add = [&](const std::string& name, const Bytes& data, bool compress) {
        // La date écrite par miniz (heure courante) est remplacée par normalize()
        return mz_zip_writer_add_mem_ex_v2(&zip, name.c_str(), data.data(), data.size(), nullptr, 0,
                                           compress ? 6u : 0u, 0, 0, nullptr, nullptr, 0, nullptr, 0) != 0;
    };
    bool ok = true;
    // Ordre fixe : manifeste, index, signature, puis le reste trié
    for (const Entry& entry : entries) {
        if (entry.path == kManifestName) {
            ok = ok && add(entry.path, entry.data, true);
        }
    }
    ok = ok && add(kIndexName, indexBytes, true);
    if (options.secretKey) {
        const Signature signature = sign(indexBytes, *options.secretKey);
        ok = ok && add(kSignatureName, Bytes(signature.begin(), signature.end()), false);
    }
    for (const Entry& entry : entries) {
        if (entry.path != kManifestName) {
            ok = ok && add(entry.path, entry.data, entry.compress);
        }
    }
    void* buffer = nullptr;
    size_t size = 0;
    if (!ok || !mz_zip_writer_finalize_heap_archive(&zip, &buffer, &size)) {
        mz_zip_writer_end(&zip);
        report.errors.push_back("emballage impossible : écriture de l'archive");
        return report;
    }
    Bytes archive(static_cast<uint8_t*>(buffer), static_cast<uint8_t*>(buffer) + size);
    mz_zip_writer_end(&zip);

    if (!normalize(archive, error)) {
        report.errors.push_back("emballage impossible : " + error);
        return report;
    }
    // Commentaire de l'archive : empreinte de l'index (EF-PCK-05)
    const std::string comment = std::string("cdpack1 sha256:") + indexHash;
    put16(archive, archive.size() - 2, static_cast<uint16_t>(comment.size()));
    archive.insert(archive.end(), comment.begin(), comment.end());

    std::ofstream out(output, std::ios::binary | std::ios::trunc);
    if (out) {
        out.write(reinterpret_cast<const char*>(archive.data()), static_cast<std::streamsize>(archive.size()));
        out.close();
    }
    if (!out) {
        report.errors.push_back(output.generic_string() + " : écriture impossible");
        return report;
    }
    std::filesystem::path sidecar = output;
    sidecar += ".sha256";
    std::ofstream side(sidecar, std::ios::binary | std::ios::trunc);
    side << indexHash << "  " << kIndexName << '\n';
    side.close();
    if (!side) {
        report.errors.push_back(sidecar.generic_string() + " : écriture impossible");
    }
    return report;
}

} // namespace cdpack
