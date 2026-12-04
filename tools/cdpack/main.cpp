// cdpack : outil d'emballage, de contrôle et de signature du pack d'interface.
// Cahier des charges « Interface définie en JSON et pack binaire », EF-PCK-01 et EF-SIG-04/05.
//
//   cdpack build  <dossier ui> -o <fichier .cdpack> --version x.y.z [--key <clé privée>]
//   cdpack check  <dossier ui | fichier .cdpack> [--pub <clé publique>] [--version x.y.z]
//   cdpack list   <fichier .cdpack> [--pub <clé publique>]
//   cdpack extract <fichier .cdpack> -o <dossier> [--pub <clé publique>]
//   cdpack schema --export <dossier ui>
//   cdpack keygen -o <préfixe>        écrit <préfixe>.key (privée) et <préfixe>.pub
//
// Code de retour : 0 réussite, 1 erreur de validation, 2 erreur d'entrée-sortie ou d'usage.

#include "core/platform_paths.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kOk = 0;
constexpr int kInvalid = 1;
constexpr int kIo = 2;

struct Args {
    std::string command;
    std::vector<std::string> positional;
    std::string output, version, key, pub;
    bool exportSchemas{false};
};

bool parse(int argc, char** argv, Args& args, std::string& error) {
    if (argc < 2) {
        error = "commande attendue";
        return false;
    }
    args.command = argv[1];
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        const auto value = [&](std::string& out) {
            if (i + 1 >= argc) {
                error = a + " : valeur attendue";
                return false;
            }
            out = argv[++i];
            return true;
        };
        if (a == "-o" || a == "--output") {
            if (!value(args.output)) return false;
        } else if (a == "--version") {
            if (!value(args.version)) return false;
        } else if (a == "--key") {
            if (!value(args.key)) return false;
        } else if (a == "--pub") {
            if (!value(args.pub)) return false;
        } else if (a == "--export") {
            args.exportSchemas = true;
        } else if (!a.empty() && a[0] == '-') {
            error = a + " : option inconnue";
            return false;
        } else {
            args.positional.push_back(a);
        }
    }
    return true;
}

void usage() {
    std::cerr << "usage :\n"
                 "  cdpack build <dossier ui> -o <fichier .cdpack> --version x.y.z [--key <clé privée>]\n"
                 "  cdpack check <dossier ui | fichier .cdpack> [--pub <clé publique>] [--version x.y.z]\n"
                 "  cdpack list <fichier .cdpack> [--pub <clé publique>]\n"
                 "  cdpack extract <fichier .cdpack> -o <dossier> [--pub <clé publique>]\n"
                 "  cdpack schema --export <dossier ui>\n"
                 "  cdpack keygen -o <préfixe>\n";
}

void print(const cdpack::Report& report) {
    for (const auto& e : report.errors) std::cerr << "erreur : " << e << '\n';
    for (const auto& w : report.warnings) std::cerr << "avertissement : " << w << '\n';
}

// Ouvre un pack ou un dossier. Sans clé publique, la signature n'est pas exigée (contrôle seul)
std::unique_ptr<cdpack::UiResources> openSource(const Args& args, const std::string& path, int& code) {
    cdpack::OpenOptions options;
    options.programVersion = args.version;
    std::string error;
    if (!args.pub.empty()) {
        if (!cdpack::readPublicKey(args.pub, options.publicKey, error)) {
            std::cerr << "erreur : " << error << '\n';
            code = kIo;
            return nullptr;
        }
    } else {
        options.requireSignature = false;
    }
    std::vector<std::string> errors;
    auto resources = cdpack::UiResources::open(cdp::pathFromUtf8(path), options, errors);
    if (!resources) {
        for (const auto& e : errors) std::cerr << "erreur : " << e << '\n';
        code = kInvalid;
    }
    return resources;
}

} // namespace

int main(int argc, char** argv) {
    Args args;
    std::string error;
    if (!parse(argc, argv, args, error)) {
        std::cerr << "cdpack : " << error << '\n';
        usage();
        return kIo;
    }

    if (args.command == "keygen") {
        if (args.output.empty()) {
            std::cerr << "cdpack keygen : -o <préfixe> attendu\n";
            return kIo;
        }
        const cdpack::KeyPair pair = cdpack::generateKeyPair();
        if (!cdpack::writeKeyFile(args.output + ".key", pair.secretKey.data(), pair.secretKey.size(), error) ||
            !cdpack::writeKeyFile(args.output + ".pub", pair.publicKey.data(), pair.publicKey.size(), error)) {
            std::cerr << "erreur : " << error << '\n';
            return kIo;
        }
        std::cout << args.output << ".key : clé privée (à garder secrète, jamais dans le dépôt)\n"
                  << args.output << ".pub : clé publique\n";
        return kOk;
    }

    if (args.command == "build") {
        if (args.positional.size() != 1 || args.output.empty() || args.version.empty()) {
            usage();
            return kIo;
        }
        cdpack::BuildOptions options;
        options.version = args.version;
        cdpack::SecretKey secret{};
        if (!args.key.empty()) {
            if (!cdpack::readSecretKey(args.key, secret, error)) {
                std::cerr << "erreur : " << error << '\n';
                return kIo;
            }
            options.secretKey = &secret;
        }
        const cdpack::Report report = cdpack::buildPack(args.positional[0], args.output, options);
        print(report);
        if (!report.ok()) return kInvalid;
        std::cout << args.output << " : pack " << (options.secretKey ? "signé" : "non signé") << " écrit\n";
        return kOk;
    }

    if (args.command == "check") {
        if (args.positional.size() != 1) {
            usage();
            return kIo;
        }
        int code = kOk;
        const auto resources = openSource(args, args.positional[0], code);
        if (!resources) return code;
        for (const auto& w : resources->takeWarnings()) std::cerr << "avertissement : " << w << '\n';
        std::cout << args.positional[0] << " : valide (" << resources->index().size() << " ressources)\n";
        return kOk;
    }

    if (args.command == "list") {
        if (args.positional.size() != 1) {
            usage();
            return kIo;
        }
        int code = kOk;
        const auto resources = openSource(args, args.positional[0], code);
        if (!resources) return code;
        for (const auto& e : resources->index()) {
            std::printf("%10llu  %s  %s\n", static_cast<unsigned long long>(e.size),
                        e.sha256.empty() ? std::string(64, '-').c_str() : e.sha256.c_str(), e.path.c_str());
        }
        return kOk;
    }

    if (args.command == "extract") {
        if (args.positional.size() != 1 || args.output.empty()) {
            usage();
            return kIo;
        }
        int code = kOk;
        const auto resources = openSource(args, args.positional[0], code);
        if (!resources) return code;
        for (const auto& e : resources->index()) {
            cdpack::Bytes data;
            if (!resources->bytes(e.path, data, error)) {
                std::cerr << "erreur : " << error << '\n';
                return kInvalid;
            }
            const std::filesystem::path target = cdp::pathFromUtf8(args.output) / cdp::pathFromUtf8(e.path);
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(), ec);
            std::ofstream out(target, std::ios::binary | std::ios::trunc);
            out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            if (!out) {
                std::cerr << "erreur : " << target.generic_string() << " : écriture impossible\n";
                return kIo;
            }
        }
        return kOk;
    }

    if (args.command == "schema") {
        if (!args.exportSchemas || args.positional.size() != 1) {
            usage();
            return kIo;
        }
        // Les énumérations fermées sont enregistrées par le code des appareils (commandes, types
        // d'éléments) : elles s'ajouteront ici au jalon J2
        nlohmann::json out = {{"_commentaire", "Énumérations fermées venues du programme (cdpack schema --export). Fichier produit, ne pas modifier à la main."}};
        for (const auto& item : cdpack::enumerations()) {
            out[item.first] = item.second;
        }
        const std::filesystem::path dir = cdp::pathFromUtf8(args.positional[0]) / "schemas";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        std::ofstream file(dir / "enumerations.json", std::ios::binary | std::ios::trunc);
        file << out.dump(2) << '\n';
        if (!file) {
            std::cerr << "erreur : " << (dir / "enumerations.json").generic_string() << " : écriture impossible\n";
            return kIo;
        }
        std::cout << (dir / "enumerations.json").generic_string() << " écrit (" << out.size() - 1 << " énumérations)\n";
        return kOk;
    }

    std::cerr << "cdpack : commande inconnue « " << args.command << " »\n";
    usage();
    return kIo;
}
