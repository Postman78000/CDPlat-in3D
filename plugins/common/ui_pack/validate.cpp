// Validation du dossier source de l'interface : manifeste, points d'entrée, JSON, schémas, ressources
// citées, messages de chaque langue (EF-JSON-09 à EF-JSON-13).

#include "plugins/common/ui_pack/internal.h"

#include <nlohmann/json-schema.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

namespace cdpack {

namespace detail {

std::filesystem::path fromUtf8(const std::string& text) {
#if defined(_WIN32)
    return std::filesystem::u8path(text);
#else
    return std::filesystem::path(text);
#endif
}

std::string issue(const std::string& file, const std::string& pointer, const std::string& value,
                  const std::string& expected) {
    std::string line = file;
    if (!pointer.empty()) {
        line += " : " + pointer;
        if (!value.empty()) {
            line += " = " + value;
        }
    }
    return line + " ; attendu : " + expected;
}

bool readFile(const std::filesystem::path& file, Bytes& out, std::string& error) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = file.generic_string() + " : fichier illisible";
        return false;
    }
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

std::vector<std::string> placeholders(const std::string& text) {
    std::set<std::string> found;
    size_t pos = 0;
    while ((pos = text.find('{', pos)) != std::string::npos) {
        const size_t end = text.find('}', pos);
        if (end == std::string::npos) {
            break;
        }
        found.insert(text.substr(pos + 1, end - pos - 1));
        pos = end + 1;
    }
    return {found.begin(), found.end()};
}

std::vector<SourceFile> listSource(const std::filesystem::path& source, std::vector<std::string>& errors) {
    std::vector<SourceFile> files;
    std::error_code ec;
    if (!std::filesystem::is_directory(source, ec)) {
        errors.push_back(source.generic_string() + " : dossier source introuvable");
        return files;
    }
    for (std::filesystem::recursive_directory_iterator it(source, ec), end; it != end;
         it.increment(ec)) {
        if (ec) {
            errors.push_back(source.generic_string() + " : lecture du dossier impossible (" +
                             ec.message() + ")");
            break;
        }
        if (it->is_symlink() || !it->is_regular_file()) {
            continue;
        }
        const std::string rel = std::filesystem::relative(it->path(), source).generic_u8string();
        if (rel.rfind("schemas/", 0) == 0 || rel == "LISEZMOI.md" || rel[0] == '.' ||
            rel.find("/.") != std::string::npos) {
            continue;
        }
        files.push_back({rel, it->path()});
    }
    std::sort(files.begin(), files.end(),
              [](const SourceFile& a, const SourceFile& b) { return a.path < b.path; });
    return files;
}

} // namespace detail

namespace {

std::map<std::string, std::vector<std::string>>& registry() {
    static std::map<std::string, std::vector<std::string>> map;
    return map;
}

bool hasExtension(const std::string& text, const char* ext) {
    const size_t n = std::char_traits<char>::length(ext);
    if (text.size() < n) {
        return false;
    }
    for (size_t i = 0; i < n; ++i) {
        if (std::tolower(static_cast<unsigned char>(text[text.size() - n + i])) != ext[i]) {
            return false;
        }
    }
    return true;
}

bool looksLikeResource(const std::string& text) {
    // Adresses web, modèles « {mbid} » et simples extensions (« .png ») ne désignent pas une ressource du pack
    if (text.find("://") != std::string::npos || text.find('{') != std::string::npos || (text[0] == '.' && text.find('/') == std::string::npos) ||
        text.find("...") != std::string::npos) {
        return false;
    }
    return hasExtension(text, ".png") || hasExtension(text, ".webp") || hasExtension(text, ".ttf") ||
           hasExtension(text, ".json");
}

std::string shortValue(const nlohmann::json& value) {
    std::string text = value.dump();
    if (text.size() > 60) {
        text = text.substr(0, 57) + "...";
    }
    return text;
}

class Collector : public nlohmann::json_schema::basic_error_handler {
public:
    explicit Collector(std::vector<std::string>& out, std::string name) : out_(out), name_(std::move(name)) {}
    void error(const nlohmann::json::json_pointer& ptr, const nlohmann::json& instance,
               const std::string& message) override {
        nlohmann::json_schema::basic_error_handler::error(ptr, instance, message);
        out_.push_back(detail::issue(name_, ptr.to_string().empty() ? "/" : ptr.to_string(),
                                     shortValue(instance), message));
    }

private:
    std::vector<std::string>& out_;
    std::string name_;
};

// Parcourt les chaînes d'un document et note celles qui désignent une ressource
void collectReferences(const nlohmann::json& node, const std::string& pointer,
                       std::vector<std::pair<std::string, std::string>>& refs) {
    if (node.is_string()) {
        const std::string text = node.get<std::string>();
        if (looksLikeResource(text) && text.find(' ') == std::string::npos) {
            refs.emplace_back(pointer, text);
        }
    } else if (node.is_array()) {
        for (size_t i = 0; i < node.size(); ++i) {
            collectReferences(node[i], pointer + "/" + std::to_string(i), refs);
        }
    } else if (node.is_object()) {
        for (const auto& item : node.items()) {
            collectReferences(item.value(), pointer + "/" + item.key(), refs);
        }
    }
}

bool parseJson(const Bytes& bytes, const std::string& name, nlohmann::json& out,
               std::vector<std::string>& errors) {
    try {
        out = nlohmann::json::parse(bytes.begin(), bytes.end());
        return true;
    } catch (const nlohmann::json::exception& e) {
        errors.push_back(name + " : JSON invalide (" + e.what() + ")");
        return false;
    }
}

void checkManifest(const nlohmann::json& m, const std::set<std::string>& files, Report& report,
                   std::vector<std::string>& entryPaths) {
    const std::string name = kManifestName;
    if (!m.is_object()) {
        report.errors.push_back(detail::issue(name, "/", shortValue(m), "un objet"));
        return;
    }
    if (!m.contains("format") || !m["format"].is_number_integer() || m["format"].get<int>() != kFormat) {
        report.errors.push_back(detail::issue(name, "/format",
                                              m.contains("format") ? shortValue(m["format"]) : "",
                                              std::to_string(kFormat)));
    }
    if (!m.contains("nom") || !m["nom"].is_string() || m["nom"].get<std::string>().empty()) {
        report.errors.push_back(detail::issue(name, "/nom", "", "un texte non vide"));
    }
    if (m.contains("version")) {
        static const std::regex semver("^[0-9]+\\.[0-9]+\\.[0-9]+$");
        if (!m["version"].is_string() || !std::regex_match(m["version"].get<std::string>(), semver)) {
            report.errors.push_back(detail::issue(name, "/version", shortValue(m["version"]), "x.y.z"));
        }
    }
    std::vector<std::string> languages;
    if (!m.contains("langues") || !m["langues"].is_array() || m["langues"].empty()) {
        report.errors.push_back(detail::issue(name, "/langues", "", "une liste non vide de langues"));
    } else {
        static const std::regex tag("^[a-z]{2}(-[A-Z]{2})?$");
        for (size_t i = 0; i < m["langues"].size(); ++i) {
            const auto& item = m["langues"][i];
            if (!item.is_string() || !std::regex_match(item.get<std::string>(), tag)) {
                report.errors.push_back(detail::issue(name, "/langues/" + std::to_string(i),
                                                      shortValue(item), "code de langue (fr, en, pt-BR)"));
            } else {
                languages.push_back(item.get<std::string>());
            }
        }
    }
    if (!m.contains("langue_par_defaut") || !m["langue_par_defaut"].is_string() ||
        std::find(languages.begin(), languages.end(), m["langue_par_defaut"].get<std::string>()) ==
            languages.end()) {
        report.errors.push_back(detail::issue(name, "/langue_par_defaut",
                                              m.contains("langue_par_defaut") ? shortValue(m["langue_par_defaut"]) : "",
                                              "une des langues de /langues"));
    }
    if (!m.contains("entrees") || !m["entrees"].is_object()) {
        report.errors.push_back(detail::issue(name, "/entrees", "", "un objet de points d'entrée"));
        return;
    }
    const auto addEntry = [&](const std::string& pointer, const nlohmann::json& value) {
        if (!value.is_string()) {
            report.errors.push_back(detail::issue(name, pointer, shortValue(value), "un chemin de ressource"));
            return;
        }
        const std::string path = value.get<std::string>();
        std::string why;
        if (!validLogicalPath(path, why)) {
            report.errors.push_back(detail::issue(name, pointer, path, "chemin logique valide (" + why + ")"));
        } else if (!files.count(path)) {
            report.errors.push_back(detail::issue(name, pointer, path, "une ressource présente dans le dossier"));
        } else {
            entryPaths.push_back(path);
        }
    };
    for (const auto& group : m["entrees"].items()) {
        const std::string base = "/entrees/" + group.key();
        if (group.value().is_array()) {
            for (size_t i = 0; i < group.value().size(); ++i) {
                addEntry(base + "/" + std::to_string(i), group.value()[i]);
            }
        } else if (group.value().is_object()) {
            for (const auto& entry : group.value().items()) {
                addEntry(base + "/" + entry.key(), entry.value());
            }
        } else {
            report.errors.push_back(detail::issue(name, base, shortValue(group.value()),
                                                  "une liste ou un objet de chemins"));
        }
    }
}

// Lettres latines accentuées (U+00C0 à U+017F) et signes d'usage courant
bool isTransliterable(const std::string& utf8) {
    for (size_t i = 0; i < utf8.size();) {
        const unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t code = c;
        size_t length = 1;
        if (c >= 0xF0) { length = 4; code = c & 0x07; }
        else if (c >= 0xE0) { length = 3; code = c & 0x0F; }
        else if (c >= 0xC0) { length = 2; code = c & 0x1F; }
        if (i + length > utf8.size()) {
            return false;
        }
        for (size_t k = 1; k < length; ++k) {
            code = (code << 6) | (static_cast<unsigned char>(utf8[i + k]) & 0x3F);
        }
        const bool ok = code < 0x80 || (code >= 0xC0 && code <= 0x17F && code != 0xD7 && code != 0xF7) ||
                        code == 0xB7 || code == 0x2014 || code == 0x2013 || code == 0x2026 || code == 0x2019;
        if (!ok) {
            return false;
        }
        i += length;
    }
    return true;
}

void checkMessages(const nlohmann::json& manifest, const std::map<std::string, nlohmann::json>& docs,
                   Report& report) {
    if (!manifest.contains("langues") || !manifest["langues"].is_array() ||
        !manifest.contains("langue_par_defaut") || !manifest["langue_par_defaut"].is_string()) {
        return;   // déjà signalé
    }
    const std::string reference = manifest["langue_par_defaut"].get<std::string>();
    const std::string refFile = "messages/" + reference + ".json";
    const auto refIt = docs.find(refFile);
    for (const auto& lang : manifest["langues"]) {
        if (!lang.is_string()) {
            continue;
        }
        const std::string file = "messages/" + lang.get<std::string>() + ".json";
        const auto it = docs.find(file);
        if (it == docs.end()) {
            report.errors.push_back(detail::issue(file, "", "", "un fichier de messages pour chaque langue déclarée"));
            continue;
        }
        if (!it->second.is_object()) {
            report.errors.push_back(detail::issue(file, "/", shortValue(it->second), "un objet clé : texte"));
            continue;
        }
        for (const auto& item : it->second.items()) {
            if (item.key().empty() || item.key()[0] == '_') {
                continue;
            }
            if (!item.value().is_string()) {
                report.errors.push_back(detail::issue(file, "/" + item.key(), shortValue(item.value()), "un texte"));
                continue;
            }
            // EF-TXT-04 : un texte d'afficheur matriciel doit se translittérer (ASCII, lettres latines
            // accentuées, quelques signes) ; sinon la langue est refusée à l'emballage
            if (item.key().find(".afficheur.") != std::string::npos &&
                !isTransliterable(item.value().get<std::string>())) {
                report.errors.push_back(detail::issue(file, "/" + item.key(), item.value().get<std::string>(),
                                                      "des caractères translittérables pour un afficheur matriciel"));
                continue;
            }
            if (refIt == docs.end() || file == refFile || !refIt->second.is_object()) {
                continue;
            }
            const auto base = refIt->second.find(item.key());
            if (base == refIt->second.end()) {
                report.errors.push_back(detail::issue(file, "/" + item.key(), "",
                                                      "une clé présente dans " + refFile));
            } else if (base->is_string() &&
                       detail::placeholders(base->get<std::string>()) !=
                           detail::placeholders(item.value().get<std::string>())) {
                report.errors.push_back(detail::issue(file, "/" + item.key(), item.value().get<std::string>(),
                                                      "les mêmes paramètres {…} que dans " + refFile));
            }
        }
        if (refIt != docs.end() && refIt->second.is_object() && file != refFile) {
            for (const auto& item : refIt->second.items()) {
                if (!item.key().empty() && item.key()[0] != '_' && !it->second.contains(item.key())) {
                    report.warnings.push_back(file + " : /" + item.key() + " absente (repli sur " + reference + ")");
                }
            }
        }
    }
}

// Un texte « @clé » d'un JSON de mise en page renvoie à une clé des messages (EF-TXT-01)
void collectTextReferences(const nlohmann::json& node, const std::string& pointer,
                       std::vector<std::pair<std::string, std::string>>& out) {
    if (node.is_string()) {
        const std::string& value = node.get_ref<const std::string&>();
        if (value.size() > 1 && value[0] == '@') {
            out.emplace_back(pointer, value.substr(1));
        }
    } else if (node.is_array()) {
        for (size_t i = 0; i < node.size(); ++i) {
            collectTextReferences(node[i], pointer + "/" + std::to_string(i), out);
        }
    } else if (node.is_object()) {
        for (const auto& item : node.items()) {
            collectTextReferences(item.value(), pointer + "/" + item.key(), out);
        }
    }
}

void checkTextReferences(const nlohmann::json& manifest, const std::map<std::string, nlohmann::json>& docs,
                         Report& report) {
    if (!manifest.contains("langue_par_defaut") || !manifest["langue_par_defaut"].is_string()) {
        return;
    }
    const auto ref = docs.find("messages/" + manifest["langue_par_defaut"].get<std::string>() + ".json");
    for (const auto& [name, doc] : docs) {
        if (name == "manifest.json" || name == "commun/clavier.json" || name.rfind("messages/", 0) == 0 || name.rfind("schemas/", 0) == 0) {
            continue;
        }
        std::vector<std::pair<std::string, std::string>> references;
        collectTextReferences(doc, "", references);
        for (const auto& [pointer, key] : references) {
            if (ref == docs.end() || !ref->second.is_object() || !ref->second.contains(key)) {
                report.errors.push_back(detail::issue(name, pointer, "@" + key,
                                                      "une clé présente dans la langue par défaut"));
            }
        }
    }
}

} // namespace

namespace detail {

void checkLoaded(const nlohmann::json& manifest, const std::set<std::string>& files,
                 const std::map<std::string, nlohmann::json>& messages, Report& report,
                 std::vector<std::string>& entries) {
    checkManifest(manifest, files, report, entries);
    checkMessages(manifest, messages, report);
}

} // namespace detail

bool validLogicalPath(std::string_view path, std::string& why) {
    if (path.empty()) {
        why = "chemin vide";
        return false;
    }
    if (path.front() == '/') {
        why = "chemin absolu";
        return false;
    }
    if (path.find('\\') != std::string_view::npos) {
        why = "« \\ » interdit, utiliser « / »";
        return false;
    }
    if (path.find(':') != std::string_view::npos) {
        why = "lecteur ou flux interdit";
        return false;
    }
    size_t start = 0;
    while (start <= path.size()) {
        const size_t end = path.find('/', start);
        const std::string_view segment = path.substr(start, end == std::string_view::npos ? path.npos : end - start);
        if (segment.empty()) {
            why = "segment vide";
            return false;
        }
        if (segment == "." || segment == "..") {
            why = "« " + std::string(segment) + " » interdit";
            return false;
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
    }
    return true;
}

void registerEnumeration(const std::string& name, std::vector<std::string> values) {
    registry()[name] = std::move(values);
}

const std::map<std::string, std::vector<std::string>>& enumerations() { return registry(); }

void validateWithSchema(const nlohmann::json& schema, const nlohmann::json& document,
                        const std::string& name, std::vector<std::string>& errors) {
    try {
        nlohmann::json_schema::json_validator validator;
        validator.set_root_schema(schema);
        Collector collector(errors, name);
        validator.validate(document, collector);
    } catch (const std::exception& e) {
        errors.push_back(name + " : schéma inutilisable (" + e.what() + ")");
    }
}

Report validateTree(const std::filesystem::path& source) {
    Report report;
    const std::vector<detail::SourceFile> files = detail::listSource(source, report.errors);
    if (!report.errors.empty()) {
        return report;
    }

    std::set<std::string> names;
    std::map<std::string, std::string> lower;
    for (const auto& file : files) {
        std::string why;
        if (!validLogicalPath(file.path, why)) {
            report.errors.push_back(detail::issue(file.path, "", "", "nom de fichier valide (" + why + ")"));
            continue;
        }
        std::string folded = file.path;
        std::transform(folded.begin(), folded.end(), folded.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const auto clash = lower.emplace(folded, file.path);
        if (!clash.second) {
            report.errors.push_back(detail::issue(file.path, "", "", "un nom qui ne diffère pas seulement par la casse de « " + clash.first->second + " »"));
        }
        std::error_code ec;
        if (std::filesystem::file_size(file.absolute, ec) > kMaxResourceBytes) {
            report.errors.push_back(detail::issue(file.path, "", "", "moins de 64 Mo"));
        }
        names.insert(file.path);
    }

    if (!names.count(kManifestName)) {
        report.errors.push_back(std::string(kManifestName) + " : fichier absent à la racine du dossier");
        return report;
    }
    for (const char* reserved : {kIndexName, kSignatureName}) {
        if (names.count(reserved)) {
            report.errors.push_back(std::string(reserved) + " : nom réservé au pack, à retirer du dossier source");
        }
    }

    std::map<std::string, nlohmann::json> docs;   // tous les JSON lus
    Bytes bytes;
    std::string error;
    for (const auto& file : files) {
        if (!hasExtension(file.path, ".json")) {
            continue;
        }
        nlohmann::json doc;
        if (!detail::readFile(file.absolute, bytes, error)) {
            report.errors.push_back(error);
        } else if (parseJson(bytes, file.path, doc, report.errors)) {
            docs[file.path] = std::move(doc);
        }
    }
    if (!docs.count(kManifestName)) {
        return report;
    }

    std::vector<std::string> entries;
    checkManifest(docs[kManifestName], names, report, entries);
    checkMessages(docs[kManifestName], docs, report);
    checkTextReferences(docs[kManifestName], docs, report);

    // Schémas facultatifs : schemas/<chemin sans .json>.schema.json
    std::set<std::string> toSchema(entries.begin(), entries.end());
    toSchema.insert(kManifestName);
    for (const std::string& path : toSchema) {
        const std::string rel = "schemas/" + path.substr(0, path.size() - 5) + ".schema.json";
        const std::filesystem::path schemaFile = source / detail::fromUtf8(rel);
        std::error_code ec;
        if (!std::filesystem::is_regular_file(schemaFile, ec) || !docs.count(path)) {
            continue;
        }
        nlohmann::json schema;
        if (detail::readFile(schemaFile, bytes, error) && parseJson(bytes, rel, schema, report.errors)) {
            validateWithSchema(schema, docs[path], path, report.errors);
        } else if (!error.empty()) {
            report.errors.push_back(error);
        }
    }

    // Ressources citées par les JSON de l'interface (hors messages)
    std::set<std::string> referenced(entries.begin(), entries.end());
    referenced.insert(kManifestName);
    for (const auto& doc : docs) {
        if (doc.first.rfind("messages/", 0) == 0) {
            continue;
        }
        std::vector<std::pair<std::string, std::string>> refs;
        collectReferences(doc.second, "", refs);
        for (const auto& ref : refs) {
            std::string why;
            if (!validLogicalPath(ref.second, why)) {
                report.errors.push_back(detail::issue(doc.first, ref.first, ref.second,
                                                      "chemin logique valide (" + why + ")"));
            } else if (!names.count(ref.second)) {
                report.errors.push_back(detail::issue(doc.first, ref.first, ref.second,
                                                      "une ressource présente dans le dossier"));
            } else {
                referenced.insert(ref.second);
            }
        }
    }
    for (const auto& file : files) {
        const bool used = referenced.count(file.path) || file.path.rfind("messages/", 0) == 0 ||
                          file.path.find("LICENSE") != std::string::npos;
        if (!used) {
            report.warnings.push_back(file.path + " : ressource orpheline (citée par aucun JSON)");
        }
    }
    return report;
}

} // namespace cdpack
