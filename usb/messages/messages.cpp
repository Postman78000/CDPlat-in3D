#include "messages.h"

#include "usb_messages_embedded.h"

#include <nlohmann/json.hpp>

#include <map>
#include <memory>
#include <mutex>

namespace cdpusb {

namespace {

using Table = std::map<std::string, std::string>;

bool parse(const std::string& json, Table& out, std::string& error) {
    const nlohmann::json root = nlohmann::json::parse(json, nullptr, false);
    if (!root.is_object()) {
        error = "usb_messages_fr.json : objet attendu";
        return false;
    }
    for (auto it = root.begin(); it != root.end(); ++it) {
        if (it.key().empty() || it.key()[0] == '_') {
            continue;                                   // commentaires
        }
        if (!it.value().is_string()) {
            error = "usb_messages_fr.json : texte attendu pour « " + it.key() + " »";
            return false;
        }
        out[it.key()] = it.value().get<std::string>();
    }
    return true;
}

std::mutex tableMutex;

std::shared_ptr<const Table>& current() {
    static std::shared_ptr<const Table> table;
    return table;
}

std::shared_ptr<const Table> table() {
    std::lock_guard<std::mutex> lock(tableMutex);
    if (!current()) {
        auto loaded = std::make_shared<Table>();
        std::string error;
        parse(std::string(reinterpret_cast<const char*>(embedded::kMessagesJson), sizeof(embedded::kMessagesJson)),
              *loaded, error);
        current() = loaded;
    }
    return current();
}

} // namespace

const std::string& message(const std::string& key) {
    // Les textes vivent autant que le programme : le tableau remplacé est gardé
    static thread_local std::shared_ptr<const Table> held;
    held = table();
    const auto it = held->find(key);
    if (it != held->end()) {
        return it->second;
    }
    static thread_local std::string missing;
    missing = key;
    return missing;
}

std::string message(const std::string& key, MessageArgs args) {
    std::string text = message(key);
    for (const auto& [name, value] : args) {
        const std::string token = std::string("{") + name + "}";
        for (size_t at = text.find(token); at != std::string::npos; at = text.find(token, at + value.size())) {
            text.replace(at, token.size(), value);
        }
    }
    return text;
}

bool loadMessages(const std::string& json, std::string& error) {
    auto loaded = std::make_shared<Table>();
    if (!parse(json, *loaded, error)) {
        return false;
    }
    std::lock_guard<std::mutex> lock(tableMutex);
    current() = loaded;
    return true;
}

void resetMessages() {
    std::lock_guard<std::mutex> lock(tableMutex);
    current().reset();
}

} // namespace cdpusb
