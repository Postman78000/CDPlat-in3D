#pragma once

// Pack d'interface : le dossier source `ui/` (JSON, images, polices) emballé dans un seul fichier
// `interface.cdpack` (archive ZIP), signé par l'auteur. Cahier des charges « Interface définie en
// JSON et pack binaire », §7 à §11 (EF-PCK, EF-SIG, EF-LOAD, EF-JSON).
//
// Contenu d'un pack :
//   manifest.json         manifeste (format, version du programme, langues, points d'entrée)
//   index.json            chemin, taille et SHA-256 de chaque ressource
//   signature.ed25519     signature Ed25519 de index.json (64 octets)
//   <ressources>          à leur chemin logique, séparateur « / », sensible à la casse
// Le commentaire de l'archive contient le SHA-256 de index.json. Les erreurs sont des phrases en
// français, une par ligne, au format « fichier : /chemin/json = valeur ; attendu : ... ».

#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace cdpack {

constexpr int kFormat = 1;                 // version du format des fichiers du pack
constexpr const char* kManifestName = "manifest.json";
constexpr const char* kIndexName = "index.json";
constexpr const char* kSignatureName = "signature.ed25519";
constexpr size_t kMaxResourceBytes = 64u * 1024 * 1024;   // ENF-SEC-01
constexpr size_t kMaxCompressionRatio = 100;               // ENF-SEC-01 : bombe ZIP

using Bytes = std::vector<uint8_t>;
using PublicKey = std::array<uint8_t, 32>;
using SecretKey = std::array<uint8_t, 64>;
using Signature = std::array<uint8_t, 64>;

// ---------------------------------------------------------------- empreintes et signature

std::string sha256Hex(const uint8_t* data, size_t size);
inline std::string sha256Hex(const Bytes& data) { return sha256Hex(data.data(), data.size()); }

struct KeyPair {
    PublicKey publicKey{};
    SecretKey secretKey{};
};
KeyPair generateKeyPair();
Signature sign(const Bytes& message, const SecretKey& secretKey);
bool verify(const Bytes& message, const Signature& signature, const PublicKey& publicKey);

// Fichiers de clés : une ligne de chiffres hexadécimaux. La clé privée ne doit jamais être commitée
bool writeKeyFile(const std::filesystem::path& file, const uint8_t* data, size_t size,
                  std::string& error);
bool readPublicKey(const std::filesystem::path& file, PublicKey& key, std::string& error);
bool readSecretKey(const std::filesystem::path& file, SecretKey& key, std::string& error);

// ---------------------------------------------------------------- validation

// Chemin logique valide : relatif, « / », sans « .. », sans « \ », sans lecteur, sans segment vide
bool validLogicalPath(std::string_view path, std::string& why);

// Énumérations fermées venues du code (commandes par appareil, types d'éléments...), exportées par
// `cdpack schema --export` pour que schémas et programme ne divergent jamais (EF-JSON-10)
void registerEnumeration(const std::string& name, std::vector<std::string> values);
const std::map<std::string, std::vector<std::string>>& enumerations();

struct Report {
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
    bool ok() const { return errors.empty(); }
};

// Valide un dossier source : manifeste, points d'entrée, JSON, schémas (`schemas/<chemin>.schema.json`,
// facultatifs), ressources citées, messages de chaque langue. `forPack` : le manifeste de la source
// n'a pas encore de `version` (ajoutée à l'emballage)
Report validateTree(const std::filesystem::path& source);

// Valide un document avec un schéma JSON (draft-07). `name` : nom du fichier pour les messages
void validateWithSchema(const nlohmann::json& schema, const nlohmann::json& document,
                        const std::string& name, std::vector<std::string>& errors);

// ---------------------------------------------------------------- emballage

struct BuildOptions {
    std::string version;                  // version du programme (D8), obligatoire
    const SecretKey* secretKey{nullptr};  // signature ; nul : pack non signé (développement sans clé)
};

// Valide `source` puis écrit `output` et `output + ".sha256"`. Reproductible : à contenu identique,
// le fichier est identique octet pour octet (EF-PCK-06). Les erreurs de validation empêchent l'écriture
Report buildPack(const std::filesystem::path& source, const std::filesystem::path& output,
                 const BuildOptions& options);

// ---------------------------------------------------------------- lecture

struct OpenOptions {
    std::string language;                 // vide : langue de l'environnement puis langue par défaut
    // Langues essayées, sans alerte, quand ni `language` ni CDPLAT_IN3D_LANG ne donnent une langue du
    // pack : réglage d'installation, puis langue du système (EF-TXT-03). Codes « fr », « en-US »…
    std::vector<std::string> fallbackLanguages;
    PublicKey publicKey{};                // clé publique attendue
    bool requireSignature{true};          // un pack sans signature valide est refusé (EF-SIG-06)
    std::string programVersion;           // vide : pas de contrôle de version (outils, tests)
    uint64_t generation{1};               // numéro de la première lecture (rechargement : précédent + 1)
};

struct IndexEntry {
    std::string path;
    uint64_t size{0};
    std::string sha256;
};

class UiResources {
public:
    // Ouvre un pack (.cdpack) ou un dossier source (développement : ni signature ni index).
    // nul + erreurs détaillées si le pack est absent, illisible, mal signé ou invalide
    static std::unique_ptr<UiResources> open(const std::filesystem::path& source,
                                             const OpenOptions& options,
                                             std::vector<std::string>& errors);
    ~UiResources();
    UiResources(const UiResources&) = delete;
    UiResources& operator=(const UiResources&) = delete;

    bool isPack() const { return pack_; }
    const nlohmann::json& manifest() const { return manifest_; }
    const std::vector<IndexEntry>& index() const { return index_; }
    bool exists(std::string_view logicalPath) const;

    // Contenu d'une ressource, empreinte et taille vérifiées. false + `error` sinon
    bool bytes(std::string_view logicalPath, Bytes& out, std::string& error) const;
    // JSON validé (analysé), mis en cache. Valeur nulle + `error` si absent ou invalide
    bool json(std::string_view logicalPath, nlohmann::json& out, std::string& error) const;

    // Texte d'une clé dans la langue choisie, repli sur la langue par défaut (une alerte par clé),
    // `{nom}` remplacés. Clé inconnue : « [clé] »
    std::string message(std::string_view key,
                        const std::map<std::string, std::string>& params = {}) const;
    const std::string& language() const { return language_; }
    // Avertissements accumulés pendant la lecture (clés de repli, clés inconnues), vidés à l'appel
    std::vector<std::string> takeWarnings() const;
    // Augmente à chaque rechargement du dossier source (rechargement à chaud, J6)
    uint64_t generation() const { return generation_; }
    // Dossier source (développement) : vrai ; pack : faux
    bool isSource() const { return !pack_; }
    // Empreinte (chemins, tailles, dates) des fichiers du dossier source tel qu'il est maintenant.
    // Vide pour un pack. Comparée à loadedStamp() pour détecter une modification (J6, EF-LOAD-07)
    std::string sourceStamp() const;
    const std::string& loadedStamp() const { return loadedStamp_; }

private:
    UiResources() = default;
    bool load(const std::filesystem::path& source, const OpenOptions& options,
              std::vector<std::string>& errors);
    bool loadPack(const OpenOptions& options, std::vector<std::string>& errors);
    bool loadSource(std::vector<std::string>& errors);
    bool loadMessages(std::vector<std::string>& errors);

    struct Archive;
    std::filesystem::path path_;
    bool pack_{false};
    nlohmann::json manifest_;
    std::vector<IndexEntry> index_;
    std::map<std::string, size_t> byPath_;
    std::string language_;
    std::string defaultLanguage_;
    std::map<std::string, std::string> messages_;
    std::map<std::string, std::string> fallbackMessages_;
    uint64_t generation_{1};
    std::string loadedStamp_;
    std::unique_ptr<Archive> archive_;
    mutable std::mutex mutex_;
    mutable std::map<std::string, nlohmann::json> jsonCache_;
    mutable std::vector<std::string> warnings_;
    mutable std::map<std::string, bool> warned_;
};

// ---------------------------------------------------------------- service partagé (EF-LOAD-02/03)

// Source de l'interface, par priorité : CDPLAT_IN3D_UI_SOURCE (dossier source, développement),
// CDPLAT_IN3D_UI_PACK, interface.cdpack à côté de l'exécutable, puis /usr/share/cdplat-in3d.
// Le pack doit porter la signature de la clé compilée et la version du programme.
std::shared_ptr<UiResources> openDefault(std::vector<std::string>& errors,
                                         const OpenOptions* base = nullptr);
// Service du processus : ouvert une fois par l'hôte (setSharedResources) ou, à défaut, au premier
// besoin. Nul si la source est introuvable ou invalide ; `errors` est alors renseigné
std::shared_ptr<UiResources> sharedResources();
void setSharedResources(std::shared_ptr<UiResources> resources);
// Relit la source du service partagé (dossier source ou pack, comme à l'ouverture). Réussite : le
// nouveau service remplace l'ancien, qui reste valide pour ceux qui le tiennent encore, et les
// caches indexés par le service se reconstruisent. Échec : l'ancien est conservé, `errors` dit
// pourquoi (EF-LOAD-07)
bool reloadSharedResources(std::vector<std::string>& errors);
std::vector<std::string> sharedErrors();
// Contenu textuel d'une ressource du service partagé ; vide si le service ou la ressource manque
std::string sharedText(std::string_view logicalPath);
// Même contenu, par référence stable (relu si le service partagé a changé depuis)
const std::string& sharedTextRef(const std::string& logicalPath);

} // namespace cdpack
