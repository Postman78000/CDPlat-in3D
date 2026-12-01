#pragma once

// Lecture des arguments d'un appel venu de la page

#include <nlohmann/json.hpp>

#include <string>

namespace cdpui {

inline std::string dumpJson(const nlohmann::json& value) {
    return value.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

// Premier argument d'un appel JavaScript
inline nlohmann::json firstArgument(const std::string& argsJson) {
    const nlohmann::json args = nlohmann::json::parse(argsJson, nullptr, false);
    return (args.is_array() && !args.empty()) ? args.front() : nlohmann::json();
}

inline std::string textField(const nlohmann::json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_string()) {
            return it->get<std::string>();
        }
    }
    return std::string();
}

inline double numberField(const nlohmann::json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_number()) {
            return it->get<double>();
        }
    }
    return 0;
}

inline bool flagField(const nlohmann::json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        return it != node.end() && it->is_boolean() && it->get<bool>();
    }
    return false;
}

} // namespace cdpui
