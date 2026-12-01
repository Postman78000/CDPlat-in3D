#pragma once

// Bibliothèque chargée à l'exécution

#include "core/platform.h"
#include "core/platform_paths.h"

#if CDP_OS_WINDOWS
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

#include <filesystem>
#include <string>

namespace webradio {

class DynamicLibrary {
public:
    DynamicLibrary() = default;
    DynamicLibrary(const DynamicLibrary&) = delete;
    DynamicLibrary& operator=(const DynamicLibrary&) = delete;

    // Windows : un chemin complet fait chercher les dépendances à côté de la
    // bibliothèque. Les bibliothèques restent chargées jusqu'à la fin
    bool open(const std::filesystem::path& file) {
#if CDP_OS_WINDOWS
        const DWORD flags = file.is_absolute() ? LOAD_WITH_ALTERED_SEARCH_PATH
                                               : LOAD_LIBRARY_SEARCH_SYSTEM32;
        handle_ = reinterpret_cast<void*>(LoadLibraryExW(file.c_str(), nullptr, flags));
#else
        handle_ = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
#endif
        return handle_ != nullptr;
    }

    template <typename Function>
    bool resolve(Function& function, const char* symbol) const {
        if (!handle_) {
            return false;
        }
#if CDP_OS_WINDOWS
        function = reinterpret_cast<Function>(reinterpret_cast<void*>(
            GetProcAddress(reinterpret_cast<HMODULE>(handle_), symbol)));
#else
        function = reinterpret_cast<Function>(dlsym(handle_, symbol));
#endif
        return function != nullptr;
    }

    explicit operator bool() const { return handle_ != nullptr; }

private:
    void* handle_{nullptr};
};

} // namespace webradio
