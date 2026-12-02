#pragma once

// Chemins de plus de 260 caractères sous Windows (ENF-11) : préfixe « \\?\ » (« \\?\UNC\ »
// pour un partage), qui exige des « \ » seulement. Sans effet ailleurs

#include "core/platform.h"

#include <filesystem>
#include <string>

namespace cdpusb {

inline std::filesystem::path nativePath(const std::filesystem::path& path) {
#if CDP_OS_WINDOWS
    std::filesystem::path preferred = path;
    preferred.make_preferred();
    const std::wstring text = preferred.wstring();
    if (text.size() >= 240 && text.compare(0, 4, L"\\\\?\\") != 0 && preferred.is_absolute()) {
        if (text.compare(0, 2, L"\\\\") == 0) {
            return std::filesystem::path(L"\\\\?\\UNC\\" + text.substr(2));
        }
        return std::filesystem::path(L"\\\\?\\" + text);
    }
    return preferred;
#else
    return path;
#endif
}

// Sans le préfixe des chemins longs : pour comparer des chemins
inline std::filesystem::path plainPath(const std::filesystem::path& path) {
#if CDP_OS_WINDOWS
    const std::wstring text = path.wstring();
    if (text.compare(0, 8, L"\\\\?\\UNC\\") == 0) {
        return std::filesystem::path(L"\\\\" + text.substr(8));
    }
    if (text.compare(0, 4, L"\\\\?\\") == 0) {
        return std::filesystem::path(text.substr(4));
    }
#endif
    return path;
}

} // namespace cdpusb
