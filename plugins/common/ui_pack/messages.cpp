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
std::string preferred;
std::shared_ptr<const MessageParams> override_;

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

} // namespace

const MessageSource& packMessages() {
    static const PackMessages source;
    return source;
}

std::string text(const std::string& key, const MessageParams& params) { return lookup(key, params, false); }

std::string journalText(const std::string& key, const MessageParams& params) {
    return lookup(key, params, true);
}

void journal(const std::string& key, const MessageParams& params) {
    std::fprintf(stderr, "%s\n", journalText(key, params).c_str());
}

void setPreferredLanguage(const std::string& code) {
    std::lock_guard<std::mutex> lock(mutex);
    preferred = code;
}

const std::string& preferredLanguage() {
    static thread_local std::string copy;
    std::lock_guard<std::mutex> lock(mutex);
    copy = preferred;
    return copy;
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
