#include "plugins/common/ui_pack/messages.h"

#include "core/platform_paths.h"
#include "plugins/common/ui_pack/ui_pack.h"

#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#endif

namespace cdpack {

namespace {

std::mutex mutex;
std::shared_ptr<const MessageParams> override_;
std::shared_ptr<const MessageSource> installed;

std::string replaceParams(std::string text, const MessageParams& params) {
    for (const auto& [name, value] : params) {
        const std::string token = "{" + name + "}";
        for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + value.size())) {
            text.replace(at, token.size(), value);
        }
    }
    return text;
}

std::string lookup(const std::string& key, const MessageParams& params, bool journalKey) {
    std::shared_ptr<const MessageParams> forced;
    {
        std::lock_guard<std::mutex> lock(mutex);
        forced = override_;
    }
    if (forced) {
        const auto it = forced->find(key);
        return replaceParams(it != forced->end() ? it->second : key, params);
    }
    std::shared_ptr<const MessageSource> external;
    {
        std::lock_guard<std::mutex> lock(mutex);
        external = installed;
    }
    if (external) {
        return external->message(key, params);
    }
    const std::shared_ptr<UiResources> resources = sharedResources();
    if (!resources) {
        return journalKey ? key : "[" + key + "]";
    }
    return resources->message(key, params);
}

class PackMessages final : public MessageSource {
public:
    std::string message(const std::string& key, const MessageParams& params) const override {
        return lookup(key, params, false);
    }
};

bool readTable(const std::string& json, MessageParams& out) {
    const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
    if (!root.is_object()) {
        return false;
    }
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (!it.key().empty() && it.key()[0] != '_' && it.value().is_string()) {
            out[it.key()] = it.value().get<std::string>();
        }
    }
    return true;
}

class JsonMessages final : public MessageSource {
public:
    JsonMessages(MessageParams chosen, MessageParams reference)
        : chosen_(std::move(chosen)), reference_(std::move(reference)) {}
    std::string message(const std::string& key, const MessageParams& params) const override {
        auto it = chosen_.find(key);
        if (it == chosen_.end()) {
            it = reference_.find(key);
            if (it == reference_.end()) {
                return "[" + key + "]";
            }
        }
        return replaceParams(it->second, params);
    }

private:
    MessageParams chosen_;
    MessageParams reference_;
};

} // namespace

std::shared_ptr<const MessageSource> makeJsonMessages(const std::string& languageJson,
                                                      const std::string& referenceJson) {
    MessageParams chosen;
    MessageParams reference;
    readTable(languageJson, chosen);
    readTable(referenceJson, reference);
    return std::make_shared<JsonMessages>(std::move(chosen), std::move(reference));
}

void installMessageSource(std::shared_ptr<const MessageSource> source) {
    std::lock_guard<std::mutex> lock(mutex);
    installed = std::move(source);
}

std::string chooseLanguage(const std::vector<std::string>& available, const std::string& fallback) {
    const auto pick = [&](const std::string& wanted) -> std::string {
        const size_t cut = wanted.find_first_of("-_.@");
        for (const std::string& candidate : {wanted, wanted.substr(0, cut)}) {
            for (const std::string& language : available) {
                if (!candidate.empty() && candidate == language) {
                    return language;
                }
            }
        }
        return {};
    };
    const char* env = std::getenv("CDPLAT_IN3D_LANG");
    for (const std::string& wanted : {preferredLanguage(), std::string(env ? env : ""), installedLanguage(),
                                      systemLanguage()}) {
        const std::string found = pick(wanted);
        if (!found.empty()) {
            return found;
        }
    }
    return fallback;
}

const MessageSource& packMessages() {
    static const PackMessages source;
    return source;
}

std::string text(const std::string& key, const MessageParams& params) { return lookup(key, params, false); }

std::string resolveText(const std::string& value) {
    return value.size() > 1 && value[0] == '@' ? text(value.substr(1)) : value;
}

std::string journalText(const std::string& key, const MessageParams& params) {
    return lookup(key, params, true);
}

void journal(const std::string& key, const MessageParams& params) {
    std::fprintf(stderr, "%s\n", journalText(key, params).c_str());
}

const std::string& preferredLanguage() {
    static const std::string none;
    return none;   // --lang passe par CDPLAT_IN3D_LANG
}

std::string systemLanguage() {
#ifdef _WIN32
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    if (GetUserDefaultLocaleName(name, LOCALE_NAME_MAX_LENGTH) > 0) {
        std::string out;
        for (const wchar_t* c = name; *c; ++c) {
            out.push_back(*c < 128 ? static_cast<char>(*c) : '?');
        }
        return out;
    }
    return {};
#else
    for (const char* variable : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = std::getenv(variable);
        if (value && *value && std::string(value) != "C" && std::string(value) != "POSIX") {
            return value;
        }
    }
    return {};
#endif
}

std::string installedLanguage() {
#ifdef _WIN32
    const std::filesystem::path file = cdp::executableDir() / "langue.txt";
#else
    const std::filesystem::path file = "/etc/cdplat-in3d/langue";
#endif
    std::ifstream in(file);
    std::string word;
    if (in >> word) {
        return word;
    }
    return {};
}

bool overrideMessages(const std::string& json, std::string& error) {
    const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
    if (!root.is_object()) {
        error = "messages : objet attendu";
        return false;
    }
    auto table = std::make_shared<MessageParams>();
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key().empty() || it.key()[0] == '_') {
            continue;
        }
        if (!it.value().is_string()) {
            error = "messages : texte attendu pour « " + it.key() + " »";
            return false;
        }
        (*table)[it.key()] = it.value().get<std::string>();
    }
    std::lock_guard<std::mutex> lock(mutex);
    override_ = table;
    return true;
}

void clearMessageOverride() {
    std::lock_guard<std::mutex> lock(mutex);
    override_.reset();
}

} // namespace cdpack
