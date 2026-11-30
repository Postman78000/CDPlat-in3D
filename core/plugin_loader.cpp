#include "plugin_loader.h"
#include "platform.h"

#if CDP_OS_WINDOWS
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

namespace cdp {

#if CDP_OS_WINDOWS
namespace {
std::string lastWindowsError() {
    const DWORD code = GetLastError();
    char* message = nullptr;
    const DWORD length = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, code, 0, reinterpret_cast<LPSTR>(&message), 0, nullptr);
    std::string text = "erreur Windows " + std::to_string(code);
    if (length > 0 && message) {
        text += " : " + std::string(message, length);
    }
    LocalFree(message);
    return text;
}
}
#endif

PluginLibrary::~PluginLibrary() {
    close();
}

bool PluginLibrary::open(const std::filesystem::path& path) {
    close();
    error_.clear();
#if CDP_OS_WINDOWS
    // Chemin absolu : dépendances cherchées à côté du plugin, puis à côté de
    // l'exécutable (SDL3.dll y est installée) et dans les dossiers système
    handle_ = reinterpret_cast<void*>(LoadLibraryExW(
        path.c_str(), nullptr,
        path.is_absolute()
            ? LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS
            : 0));
    if (!handle_) {
        error_ = lastWindowsError();
    }
#else
    handle_ = dlopen(path.c_str(), RTLD_LAZY);
    if (!handle_) {
        const char* message = dlerror();
        error_ = message ? message : "dlopen : erreur inconnue";
    }
#endif
    return handle_ != nullptr;
}

void PluginLibrary::close() {
    if (!handle_) {
        return;
    }
#if CDP_OS_WINDOWS
    FreeLibrary(reinterpret_cast<HMODULE>(handle_));
#else
    dlclose(handle_);
#endif
    handle_ = nullptr;
}

void* PluginLibrary::symbol(const char* name) {
    if (!handle_) {
        return nullptr;
    }
#if CDP_OS_WINDOWS
    void* address = reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(handle_), name));
    if (!address) {
        error_ = lastWindowsError();
    }
#else
    void* address = dlsym(handle_, name);
    if (!address) {
        const char* message = dlerror();
        error_ = message ? message : "symbole introuvable";
    }
#endif
    return address;
}

} // namespace cdp
