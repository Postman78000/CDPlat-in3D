#include "platform_paths.h"
#include "platform.h"

#include <cstdlib>
#include <fstream>
#include <system_error>

#if CDP_OS_WINDOWS
  #include <windows.h>
  #include <shlobj.h>
#endif

namespace fs = std::filesystem;

namespace cdp {

std::string pathToUtf8(const fs::path& path) {
    return path.u8string();
}

fs::path pathFromUtf8(const std::string& utf8) {
    return fs::u8path(utf8);
}

#if CDP_OS_LINUX
namespace {
fs::path envPath(const char* name) {
    const char* value = std::getenv(name);
    return (value && value[0] != '\0') ? fs::path(value) : fs::path();
}
}
#endif

fs::path cacheDir() {
    fs::path dir;
#if CDP_OS_WINDOWS
    PWSTR localAppData = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData))) {
        dir = fs::path(localAppData) / L"CDPlat-in3D" / L"cache";
    }
    CoTaskMemFree(localAppData);
    if (dir.empty()) {
        std::error_code ec;
        dir = fs::temp_directory_path(ec) / L"CDPlat-in3D";
    }
#else
    const fs::path xdg = envPath("XDG_CACHE_HOME");
    const fs::path home = envPath("HOME");
    if (xdg.is_absolute()) {
        dir = xdg / "cdplat-in3d";
    } else if (!home.empty()) {
        dir = home / ".cache" / "cdplat-in3d";
    } else {
        dir = "/tmp/cdplat-in3d";
    }
#endif
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

namespace {

// Variable d'environnement non vide, sinon vide
std::string environmentText(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

} // namespace

fs::path dataDirPath() {
    fs::path dir;
    const std::string chosen = environmentText("CDPLAT_IN3D_DATA_DIR");
    const std::string state = environmentText("CDPLAT_IN3D_STATE_DIR");
    if (!chosen.empty()) {
        dir = pathFromUtf8(chosen);
    } else if (!state.empty()) {
        dir = pathFromUtf8(state) / "data";
    } else {
#if CDP_OS_WINDOWS
        PWSTR localAppData = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData))) {
            dir = fs::path(localAppData) / L"CDPlat-in3D" / L"data";
        }
        CoTaskMemFree(localAppData);
        if (dir.empty()) {
            std::error_code ec;
            dir = fs::temp_directory_path(ec) / L"CDPlat-in3D-data";
        }
#else
        const fs::path xdg = envPath("XDG_DATA_HOME");
        const fs::path home = envPath("HOME");
        if (xdg.is_absolute()) {
            dir = xdg / "cdplat-in3d";
        } else if (!home.empty()) {
            dir = home / ".local" / "share" / "cdplat-in3d";
        } else {
            dir = "/tmp/cdplat-in3d-data";
        }
#endif
    }
    return dir;
}

fs::path dataDir() {
    const fs::path dir = dataDirPath();
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

fs::path userDbFile() {
    return dataDir() / "cdplat.db";
}

fs::path coverDir() {
    const fs::path dir = dataDir() / "covers";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

fs::path settingsDir() {
#if CDP_OS_WINDOWS
    PWSTR roaming = nullptr;
    fs::path dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming))) {
        dir = fs::path(roaming) / L"CDPlat-in3D";
    }
    CoTaskMemFree(roaming);
    if (dir.empty()) {
        std::error_code ec;
        dir = fs::temp_directory_path(ec) / L"CDPlat-in3D";
    }
    return dir;
#else
    const fs::path xdg = envPath("XDG_CONFIG_HOME");
    const fs::path home = envPath("HOME");
    if (xdg.is_absolute()) {
        return xdg / "cdplat-in3d";
    }
    if (!home.empty()) {
        return home / ".config" / "cdplat-in3d";
    }
    return "/tmp/cdplat-in3d-config";
#endif
}

fs::path cacheFile(const std::string& name) {
    return cacheDir() / pathFromUtf8(name);
}

bool ensureCacheDir(std::string& error) {
    error.clear();
    const fs::path dir = cacheDir();
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        error = "dossier de cache impossible a creer : " + pathToUtf8(dir);
        return false;
    }
    // Les droits ne se lisent pas de façon portable : on écrit réellement
    const fs::path probe = dir / ".ecriture";
    bool written = false;
    {
        std::ofstream out(probe, std::ios::binary | std::ios::trunc);
        out << "ok";
        out.flush();
        written = out.good();
    }
    fs::remove(probe, ec);
    if (!written) {
        error = "dossier de cache non inscriptible : " + pathToUtf8(dir);
    }
    return written;
}

fs::path executableDir() {
#if CDP_OS_WINDOWS
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                                static_cast<DWORD>(buffer.size()));
        if (length == 0) {
            return fs::path();
        }
        if (length < buffer.size()) {
            buffer.resize(length);
            return fs::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    std::error_code ec;
    const fs::path exe = fs::read_symlink("/proc/self/exe", ec);
    return ec ? fs::path() : exe.parent_path();
#endif
}

const char* pluginExtension() {
#if CDP_OS_WINDOWS
    return ".dll";
#else
    return ".so";
#endif
}

std::vector<fs::path> pluginCandidates(const std::string& name) {
    const std::string file = name + pluginExtension();
    std::vector<fs::path> out;
    const fs::path exe = executableDir();
    if (!exe.empty()) {
        out.push_back(exe / "plugins" / file);
    }
    out.push_back(fs::path("build") / "plugins" / file);
    out.push_back(fs::path("plugins") / file);
#if CDP_OS_LINUX
    const fs::path installed = "/usr/local/lib/cdplat-in3d/plugins";
    out.push_back(installed / name / file);
    out.push_back(installed / file);
#endif
    return out;
}

std::vector<fs::path> webRootCandidates() {
    std::vector<fs::path> out;
    const fs::path exe = executableDir();
    if (!exe.empty()) {
        out.push_back(exe / "web");
        out.push_back(exe.parent_path() / "share" / "cdplat-in3d" / "web");
    }
#if CDP_OS_LINUX
    out.push_back("/usr/local/share/cdplat-in3d/web");
#endif
    return out;
}

fs::path findPlugin(const std::string& name) {
    const std::vector<fs::path> candidates = pluginCandidates(name);
    for (const auto& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(candidate, ec)) {
            // Un nom sans séparateur serait cherché dans les dossiers système
            const fs::path absolute = fs::absolute(candidate, ec);
            return ec ? candidate : absolute;
        }
    }
    return candidates.front();
}

int moveFiles(const fs::path& from, const fs::path& to, const std::string& prefix) {
    std::error_code ec;
    if (!fs::is_directory(from, ec) || fs::equivalent(from, to, ec)) {
        return 0;
    }

    ec.clear();
    std::vector<fs::path> sources;
    for (fs::directory_iterator it(from, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code statError;
        if (it->is_regular_file(statError) &&
            pathToUtf8(it->path().filename()).rfind(prefix, 0) == 0) {
            sources.push_back(it->path());
        }
    }

    int moved = 0;
    for (const auto& source : sources) {
        const fs::path target = to / source.filename();
        std::error_code moveError;
        if (fs::exists(target, moveError)) {
            continue;
        }
        fs::rename(source, target, moveError);
        if (moveError) {
            // Autre système de fichiers : copie puis suppression
            moveError.clear();
            if (!fs::copy_file(source, target, moveError)) {
                continue;
            }
            fs::remove(source, moveError);
        }
        ++moved;
    }
    return moved;
}

void migrateLegacyCaches() {
#if CDP_OS_LINUX
    const fs::path target = cacheDir();
    const fs::path home = envPath("HOME");
    if (!home.empty()) {
        moveFiles(home / ".cache" / "cdplayer", target);
    }
    moveFiles(".cache", target, "musicbrainz_");
    moveFiles(".cache", target, "cover_");
#endif
}

} // namespace cdp
