#include "messages.h"

#include "plugins/common/ui_pack/messages.h"

#include <nlohmann/json.hpp>

namespace cdpusb {

namespace {

// Les clés du code sont celles de la zone USB ; dans les fichiers de langue elles portent le préfixe
// « usb. » (EF-TXT-01, EF-TXT-02)
std::string packKey(const std::string& key) { return "usb." + key; }

} // namespace

const std::string& message(const std::string& key) {
    // Valable jusqu'au prochain appel du même fil
    static thread_local std::string held;
    held = cdpack::text(packKey(key));
    return held;
}

std::string message(const std::string& key, MessageArgs args) {
    cdpack::MessageParams params;
    for (const auto& [name, value] : args) {
        params[name] = value;
    }
    return cdpack::text(packKey(key), params);
}

bool loadMessages(const std::string& json, std::string& error) {
    nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
    if (!root.is_object()) {
        error = "messages : objet attendu";
        return false;
    }
    nlohmann::json prefixed = nlohmann::json::object();
    for (auto it = root.begin(); it != root.end(); ++it) {
        prefixed[it.key().empty() || it.key()[0] == '_' ? it.key() : packKey(it.key())] = it.value();
    }
    return cdpack::overrideMessages(prefixed.dump(), error);
}

void resetMessages() { cdpack::clearMessageOverride(); }

} // namespace cdpusb
