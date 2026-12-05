// Lecture du pack (ou du dossier source) : vérification de la signature AVANT toute analyse du
// contenu, empreinte de chaque ressource à sa lecture, refus des chemins dangereux et des bombes ZIP
// (EF-LOAD-01 à EF-LOAD-05, EF-SIG-06, ENF-SEC-01).

#include "plugins/common/ui_pack/internal.h"

#include <miniz.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>

namespace cdpack {

namespace {

bool hasPrefix(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

std::string replaceAll(std::string text, const std::string& from, const std::string& to) {
    for (size_t pos = 0; (pos = text.find(from, pos)) != std::string::npos; pos += to.size()) {
        text.replace(pos, from.size(), to);
    }
    return text;
}

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

FILE* openBinary(const std::filesystem::path& file) {
#if defined(_WIN32)
    return _wfopen(file.c_str(), L"rb");
#else
    return std::fopen(file.c_str(), "rb");
#endif
}

} // namespace

struct UiResources::Archive {
    mz_zip_archive zip{};
    FILE* file{nullptr};
    std::vector<int> indexByEntry;   // numéro d'entrée ZIP de chaque ressource de index_
    std::string comment;

    ~Archive() {
        mz_zip_reader_end(&zip);
        if (file) {
            std::fclose(file);
        }
    }
};

UiResources::~UiResources() = default;

std::unique_ptr<UiResources> UiResources::open(const std::filesystem::path& source,
                                               const OpenOptions& options,
                                               std::vector<std::string>& errors) {
    std::unique_ptr<UiResources> resources(new UiResources());
    if (!resources->load(source, options, errors)) {
        return nullptr;
    }
    return resources;
}

bool UiResources::load(const std::filesystem::path& source, const OpenOptions& options,
                       std::vector<std::string>& errors) {
    path_ = source;
    generation_ = options.generation;
    std::error_code ec;
    if (std::filesystem::is_directory(source, ec)) {
        pack_ = false;
        loadedStamp_ = sourceStamp();   // avant la lecture : une modification en cours la fera relire
        if (!loadSource(errors)) {
            return false;
        }
    } else if (std::filesystem::is_regular_file(source, ec)) {
        pack_ = true;
        if (!loadPack(options, errors)) {
            return false;
        }
    } else {
        errors.push_back(source.generic_string() + " : pack d'interface introuvable");
        return false;
    }

    // Version du pack = version du programme (D8)
    if (pack_ && !options.programVersion.empty()) {
        const std::string version = manifest_.value("version", std::string());
        if (version != options.programVersion) {
            errors.push_back("manifest.json : /version = " + version + " ; attendu : " +
                             options.programVersion + " (version du programme)");
            return false;
        }
    }

    defaultLanguage_ = manifest_.value("langue_par_defaut", std::string("fr"));
    language_ = options.language;
    if (language_.empty()) {
        if (const char* env = std::getenv("CDPLAT_IN3D_LANG")) {
            language_ = env;
        }
    }
    const auto& languages = manifest_["langues"];
    if (language_.empty()) {
        // Réglage d'installation puis langue du système : « en-US », « fr_FR.UTF-8 » -> « en », « fr »
        for (const std::string& wanted : options.fallbackLanguages) {
            std::string code = wanted;
            const size_t cut = code.find_first_of("-_.@");
            const std::string base = cut == std::string::npos ? code : code.substr(0, cut);
            for (const std::string& candidate : {code, base}) {
                if (!candidate.empty() &&
                    std::find(languages.begin(), languages.end(), candidate) != languages.end()) {
                    language_ = candidate;
                    break;
                }
            }
            if (!language_.empty()) {
                break;
            }
        }
    }
    if (language_.empty() ||
        std::find(languages.begin(), languages.end(), language_) == languages.end()) {
        if (!language_.empty()) {
            warnings_.push_back("langue « " + language_ + " » absente du pack, repli sur « " +
                                defaultLanguage_ + " »");
        }
        language_ = defaultLanguage_;
    }
    return loadMessages(errors);
}

// --------------------------------------------------------------------------- dossier source

std::string UiResources::sourceStamp() const {
    if (pack_) {
        return {};
    }
    std::vector<std::string> ignored;
    std::string stamp;
    for (const auto& file : detail::listSource(path_, ignored)) {
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(file.absolute, ec);
        stamp += file.path + '|' + std::to_string(std::filesystem::file_size(file.absolute, ec)) + '|' +
                 std::to_string(ec ? 0LL : static_cast<long long>(time.time_since_epoch().count())) + '\n';
    }
    return stamp;
}

bool UiResources::loadSource(std::vector<std::string>& errors) {
    const Report report = validateTree(path_);
    warnings_.insert(warnings_.end(), report.warnings.begin(), report.warnings.end());
    if (!report.ok()) {
        errors.insert(errors.end(), report.errors.begin(), report.errors.end());
        return false;
    }
    for (const auto& file : detail::listSource(path_, errors)) {
        IndexEntry entry;
        entry.path = file.path;
        std::error_code ec;
        entry.size = std::filesystem::file_size(file.absolute, ec);
        byPath_[entry.path] = index_.size();
        index_.push_back(std::move(entry));
    }
    Bytes bytes;
    std::string error;
    if (!detail::readFile(path_ / kManifestName, bytes, error)) {
        errors.push_back(error);
        return false;
    }
    manifest_ = nlohmann::json::parse(bytes.begin(), bytes.end());
    return true;
}

// --------------------------------------------------------------------------- pack

bool UiResources::loadPack(const OpenOptions& options, std::vector<std::string>& errors) {
    archive_ = std::make_unique<Archive>();
    mz_zip_zero_struct(&archive_->zip);
    archive_->file = openBinary(path_);
    if (!archive_->file) {
        errors.push_back(path_.generic_string() + " : pack illisible");
        return false;
    }
    std::error_code ec;
    const uint64_t fileSize = std::filesystem::file_size(path_, ec);
    if (!mz_zip_reader_init_cfile(&archive_->zip, archive_->file, static_cast<mz_uint64>(fileSize), 0)) {
        errors.push_back(path_.generic_string() + " : archive ZIP illisible ou corrompue (" +
                         mz_zip_get_error_string(mz_zip_get_last_error(&archive_->zip)) + ")");
        return false;
    }

    // Commentaire de l'archive : cherché à la fin du fichier
    {
        const size_t tail = static_cast<size_t>(std::min<uint64_t>(fileSize, 22 + 65535));
        Bytes buffer(tail);
        std::fseek(archive_->file, static_cast<long>(fileSize - tail), SEEK_SET);
        if (std::fread(buffer.data(), 1, tail, archive_->file) == tail) {
            for (size_t i = tail >= 22 ? tail - 22 + 1 : 0; i-- > 0;) {
                if (buffer[i] == 0x50 && buffer[i + 1] == 0x4b && buffer[i + 2] == 5 && buffer[i + 3] == 6) {
                    const size_t length = static_cast<size_t>(buffer[i + 20] | (buffer[i + 21] << 8));
                    if (i + 22 + length <= tail) {
                        archive_->comment.assign(reinterpret_cast<const char*>(&buffer[i + 22]), length);
                    }
                    break;
                }
            }
        }
    }

    // Noms, tailles et taux de compression de toutes les entrées, avant tout décodage
    const mz_uint count = mz_zip_reader_get_num_files(&archive_->zip);
    std::map<std::string, mz_uint> entries;
    std::set<std::string> lowered;
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&archive_->zip, i, &stat)) {
            errors.push_back(path_.generic_string() + " : entrée " + std::to_string(i) + " illisible");
            return false;
        }
        const std::string name = stat.m_filename;
        std::string why;
        if (stat.m_is_directory) {
            continue;
        }
        if (!validLogicalPath(name, why)) {
            errors.push_back(path_.generic_string() + " : entrée « " + name + " » refusée (" + why + ")");
            return false;
        }
        if (stat.m_is_encrypted || !stat.m_is_supported) {
            errors.push_back(path_.generic_string() + " : entrée « " + name + " » chiffrée ou de méthode non prise en charge");
            return false;
        }
        if (stat.m_uncomp_size > kMaxResourceBytes ||
            (stat.m_comp_size > 0 && stat.m_uncomp_size / stat.m_comp_size > kMaxCompressionRatio &&
             stat.m_uncomp_size > 4096)) {
            errors.push_back(path_.generic_string() + " : entrée « " + name + " » refusée (taille ou taux de compression excessif)");
            return false;
        }
        if (!lowered.insert(toLower(name)).second || !entries.emplace(name, i).second) {
            errors.push_back(path_.generic_string() + " : entrée « " + name + " » en double");
            return false;
        }
    }

    const auto extract = [&](const std::string& name, Bytes& out) {
        const auto it = entries.find(name);
        if (it == entries.end()) {
            return false;
        }
        size_t size = 0;
        void* data = mz_zip_reader_extract_to_heap(&archive_->zip, it->second, &size, 0);
        if (!data) {
            return false;
        }
        out.assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
        mz_free(data);
        return true;
    };

    // 1. Signature, avant d'analyser quoi que ce soit (ENF-SEC-01)
    Bytes indexBytes;
    if (!extract(kIndexName, indexBytes)) {
        errors.push_back(path_.generic_string() + " : " + kIndexName + " absent du pack");
        return false;
    }
    const std::string expected = std::string("cdpack1 sha256:") + sha256Hex(indexBytes);
    if (archive_->comment != expected) {
        errors.push_back(path_.generic_string() + " : signature invalide : le pack a été modifié après sa fabrication (empreinte de l'index différente de celle de l'archive)");
        return false;
    }
    Bytes signatureBytes;
    if (!extract(kSignatureName, signatureBytes)) {
        if (options.requireSignature) {
            errors.push_back(path_.generic_string() + " : pack non signé");
            return false;
        }
        warnings_.push_back("pack non signé");
    } else {
        Signature signature{};
        if (signatureBytes.size() != signature.size()) {
            errors.push_back(path_.generic_string() + " : signature invalide : taille inattendue");
            return false;
        }
        std::copy(signatureBytes.begin(), signatureBytes.end(), signature.begin());
        if (!verify(indexBytes, signature, options.publicKey)) {
            errors.push_back(path_.generic_string() +
                             " : signature invalide : le pack a été modifié après sa signature, ou signé par une autre clé");
            return false;
        }
    }

    // 2. Index
    nlohmann::json index;
    try {
        index = nlohmann::json::parse(indexBytes.begin(), indexBytes.end());
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(std::string(kIndexName) + " : JSON invalide (" + e.what() + ")");
        return false;
    }
    if (!index.is_object() || index.value("format", 0) != kFormat || !index.contains("entrees") ||
        !index["entrees"].is_array()) {
        errors.push_back(detail::issue(kIndexName, "/format", index.is_object() ? index.value("format", std::string()) : "",
                                       "format " + std::to_string(kFormat) + " avec une liste d'entrées"));
        return false;
    }
    for (const auto& item : index["entrees"]) {
        IndexEntry entry;
        if (!item.is_object() || !item.value("chemin", std::string()).size() || !item.contains("taille") ||
            !item["taille"].is_number_unsigned() || !item.value("sha256", std::string()).size()) {
            errors.push_back(std::string(kIndexName) + " : entrée mal formée");
            return false;
        }
        entry.path = item["chemin"].get<std::string>();
        entry.size = item["taille"].get<uint64_t>();
        entry.sha256 = item["sha256"].get<std::string>();
        if (!entries.count(entry.path)) {
            errors.push_back(std::string(kIndexName) + " : « " + entry.path + " » absente de l'archive");
            return false;
        }
        byPath_[entry.path] = index_.size();
        index_.push_back(std::move(entry));
    }
    for (const auto& entry : entries) {
        if (entry.first != kIndexName && entry.first != kSignatureName && !byPath_.count(entry.first)) {
            errors.push_back(path_.generic_string() + " : « " + entry.first + " » ajoutée à l'archive hors de l'index");
            return false;
        }
    }
    archive_->indexByEntry.assign(index_.size(), 0);
    for (size_t i = 0; i < index_.size(); ++i) {
        archive_->indexByEntry[i] = static_cast<int>(entries.at(index_[i].path));
    }

    // 3. Manifeste et messages, avec les mêmes contrôles que pour un dossier
    Bytes manifestBytes;
    std::string error;
    if (!bytes(kManifestName, manifestBytes, error)) {
        errors.push_back(error);
        return false;
    }
    try {
        manifest_ = nlohmann::json::parse(manifestBytes.begin(), manifestBytes.end());
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(std::string(kManifestName) + " : JSON invalide (" + e.what() + ")");
        return false;
    }
    std::set<std::string> names;
    for (const auto& entry : index_) {
        names.insert(entry.path);
    }
    std::map<std::string, nlohmann::json> messageDocs;
    for (const auto& entry : index_) {
        if (hasPrefix(entry.path, "messages/")) {
            Bytes data;
            if (!bytes(entry.path, data, error)) {
                errors.push_back(error);
                return false;
            }
            try {
                messageDocs[entry.path] = nlohmann::json::parse(data.begin(), data.end());
            } catch (const nlohmann::json::exception& e) {
                errors.push_back(entry.path + " : JSON invalide (" + e.what() + ")");
                return false;
            }
        }
    }
    Report report;
    std::vector<std::string> unused;
    detail::checkLoaded(manifest_, names, messageDocs, report, unused);
    warnings_.insert(warnings_.end(), report.warnings.begin(), report.warnings.end());
    if (!report.ok()) {
        errors.insert(errors.end(), report.errors.begin(), report.errors.end());
        return false;
    }
    return true;
}

bool UiResources::loadMessages(std::vector<std::string>& errors) {
    const auto read = [&](const std::string& lang, std::map<std::string, std::string>& out) {
        nlohmann::json doc;
        std::string error;
        if (!json("messages/" + lang + ".json", doc, error)) {
            errors.push_back(error);
            return false;
        }
        for (const auto& item : doc.items()) {
            if (!item.key().empty() && item.key()[0] != '_' && item.value().is_string()) {
                out[item.key()] = item.value().get<std::string>();
            }
        }
        return true;
    };
    if (!read(defaultLanguage_, fallbackMessages_)) {
        return false;
    }
    if (language_ == defaultLanguage_) {
        messages_ = fallbackMessages_;
        return true;
    }
    return read(language_, messages_);
}

// --------------------------------------------------------------------------- accès

bool UiResources::exists(std::string_view logicalPath) const {
    return byPath_.count(std::string(logicalPath)) != 0;
}

bool UiResources::bytes(std::string_view logicalPath, Bytes& out, std::string& error) const {
    const std::string name(logicalPath);
    std::string why;
    if (!validLogicalPath(name, why)) {
        error = name + " : chemin refusé (" + why + ")";
        return false;
    }
    const auto it = byPath_.find(name);
    if (it == byPath_.end()) {
        error = name + " : ressource absente du " + (pack_ ? "pack" : "dossier d'interface");
        return false;
    }
    const IndexEntry& entry = index_[it->second];
    if (!pack_) {
        return detail::readFile(path_ / detail::fromUtf8(name), out, error);
    }
    std::lock_guard<std::mutex> lock(mutex_);
    size_t size = 0;
    void* data = mz_zip_reader_extract_to_heap(&archive_->zip, static_cast<mz_uint>(archive_->indexByEntry[it->second]), &size, 0);
    if (!data) {
        error = name + " : lecture impossible dans le pack";
        return false;
    }
    out.assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
    mz_free(data);
    if (out.size() != entry.size || sha256Hex(out) != entry.sha256) {
        out.clear();
        error = name + " : empreinte ou taille différente de l'index : le pack est altéré";
        return false;
    }
    return true;
}

bool UiResources::json(std::string_view logicalPath, nlohmann::json& out, std::string& error) const {
    const std::string name(logicalPath);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = jsonCache_.find(name);
        if (it != jsonCache_.end()) {
            out = it->second;
            return true;
        }
    }
    Bytes data;
    if (!bytes(logicalPath, data, error)) {
        return false;
    }
    try {
        out = nlohmann::json::parse(data.begin(), data.end());
    } catch (const nlohmann::json::exception& e) {
        error = name + " : JSON invalide (" + e.what() + ")";
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    jsonCache_[name] = out;
    return true;
}

std::string UiResources::message(std::string_view key, const std::map<std::string, std::string>& params) const {
    const std::string name(key);
    std::string text;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = messages_.find(name);
        if (it != messages_.end()) {
            text = it->second;
        } else {
            it = fallbackMessages_.find(name);
            const bool known = it != fallbackMessages_.end();
            if (!warned_[name] && name.rfind("journal.", 0) != 0) {   // EF-TXT-07 : sans alerte, pour ne pas boucler
                warned_[name] = true;
                warnings_.push_back(known ? "message « " + name + " » absent de la langue « " + language_ +
                                                "», repli sur « " + defaultLanguage_ + " »"
                                          : "message « " + name + " » inconnu");
            }
            text = known ? it->second : "[" + name + "]";
        }
    }
    for (const auto& param : params) {
        text = replaceAll(text, "{" + param.first + "}", param.second);
    }
    return text;
}

std::vector<std::string> UiResources::takeWarnings() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> out;
    out.swap(warnings_);
    return out;
}

} // namespace cdpack
