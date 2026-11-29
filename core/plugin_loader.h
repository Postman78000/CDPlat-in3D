#pragma once

#include <filesystem>
#include <string>

namespace cdp {

// Chargement d'une bibliothèque dynamique (dlopen / LoadLibraryW).
// L'objet doit survivre à tout objet créé par la bibliothèque.
class PluginLibrary {
public:
    PluginLibrary() = default;
    ~PluginLibrary();
    PluginLibrary(const PluginLibrary&) = delete;
    PluginLibrary& operator=(const PluginLibrary&) = delete;

    bool open(const std::filesystem::path& path);
    void close();
    void* symbol(const char* name);
    const std::string& error() const { return error_; }

private:
    void* handle_{nullptr};
    std::string error_;
};

} // namespace cdp
