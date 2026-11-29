#ifndef PLUGIN_CONFIG_H
#define PLUGIN_CONFIG_H

#include <string>
#include <vector>
#include <map>

class PluginConfig {
public:
    struct Plugin {
        std::string name;
        std::string description;
    };

    PluginConfig();
    
    // Load configuration from file
    bool load(const std::string& config_file);
    
    // Get default plugin name
    std::string getDefaultPlugin() const;
    
    // Get list of available plugins
    std::vector<Plugin> getAvailablePlugins() const;
    
    // Get plugin search paths
    std::vector<std::string> getSearchPaths() const;
    
    // Find a plugin by name
    std::string findPlugin(const std::string& plugin_name) const;
    
private:
    std::string default_plugin_;
    std::vector<std::string> search_paths_;
    std::vector<Plugin> available_plugins_;
    
    std::string trim(const std::string& str);
    std::vector<std::string> split(const std::string& str, char delimiter);
};

#endif // PLUGIN_CONFIG_H
