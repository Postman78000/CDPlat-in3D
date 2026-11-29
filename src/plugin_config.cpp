#include "plugin_config.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iostream>
#include "runtime_log.h"

PluginConfig::PluginConfig() : default_plugin_("player_champagne") {
}

std::string PluginConfig::trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

std::vector<std::string> PluginConfig::split(const std::string& str, char delimiter) {
    std::vector<std::string> tokens;
    std::stringstream ss(str);
    std::string token;
    while (std::getline(ss, token, delimiter)) {
        std::string trimmed = trim(token);
        if (!trimmed.empty()) {
            tokens.push_back(trimmed);
        }
    }
    return tokens;
}

bool PluginConfig::load(const std::string& config_file) {
    std::ifstream file(config_file);
    if (!file.is_open()) {
        runtime_log::verboseEnvf("Warning: Could not open plugin config file: %s\n", config_file.c_str());
        return false;
    }

    std::string line;
    std::string current_section;
    
    while (std::getline(file, line)) {
        line = trim(line);
        
        // Skip comments and empty lines
        if (line.empty() || line[0] == '#') {
            continue;
        }
        
        // Check for section headers
        if (line[0] == '[' && line[line.length() - 1] == ']') {
            current_section = line.substr(1, line.length() - 2);
            continue;
        }
        
        // Parse key=value pairs
        size_t eq_pos = line.find('=');
        if (eq_pos == std::string::npos) {
            continue;
        }
        
        std::string key = trim(line.substr(0, eq_pos));
        std::string value = trim(line.substr(eq_pos + 1));
        
        if (current_section == "plugins") {
            if (key == "default") {
                default_plugin_ = value;
            } else if (key == "search_paths") {
                search_paths_ = split(value, ':');
            } else if (key == "available_plugins") {
                std::vector<std::string> plugins = split(value, ',');
                for (const auto& plugin_entry : plugins) {
                    size_t colon_pos = plugin_entry.find(':');
                    if (colon_pos != std::string::npos) {
                        Plugin p;
                        p.name = trim(plugin_entry.substr(0, colon_pos));
                        p.description = trim(plugin_entry.substr(colon_pos + 1));
                        available_plugins_.push_back(p);
                    }
                }
            }
        }
    }
    
    return true;
}

std::string PluginConfig::getDefaultPlugin() const {
    return default_plugin_;
}

std::vector<PluginConfig::Plugin> PluginConfig::getAvailablePlugins() const {
    return available_plugins_;
}

std::vector<std::string> PluginConfig::getSearchPaths() const {
    return search_paths_;
}

std::string PluginConfig::findPlugin(const std::string& plugin_name) const {
    for (const auto& path : search_paths_) {
        std::string full_path = path + "/" + plugin_name + ".so";
        std::ifstream f(full_path);
        if (f.good()) {
            return full_path;
        }
    }
    return "";
}
