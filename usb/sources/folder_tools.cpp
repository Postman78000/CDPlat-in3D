#include "folder_tools.h"

#include "core/platform.h"
#include "core/platform_paths.h"

#include <algorithm>
#include <cctype>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#if CDP_OS_WINDOWS
  #include <windows.h>
#else
  #include <sys/vfs.h>
#endif

namespace cdpusb {

namespace fs = std::filesystem;

bool looksLikeNetworkPath(const std::string& path) {
    if (path.compare(0, 8, "\\\\?\\UNC\\") == 0) {
        return true;
    }
    if (path.compare(0, 4, "\\\\?\\") == 0 || path.compare(0, 4, "\\\\.\\") == 0) {
        return false;               // chemin local au format long
    }
    if (path.compare(0, 2, "\\\\") == 0) {
        return true;                // \\serveur\partage
    }
    // GVFS : /run/user/<uid>/gvfs/..., ou ~/.gvfs
    const size_t gvfs = path.find("/gvfs");
    if (path.compare(0, 10, "/run/user/") == 0 && gvfs != std::string::npos &&
        (path.size() == gvfs + 5 || path[gvfs + 5] == '/')) {
        return true;
    }
    return path.find("/.gvfs") != std::string::npos;
}

UsbKey::Kind classifyFolder(const fs::path& folder) {
    if (looksLikeNetworkPath(cdp::pathToUtf8(folder))) {
        return UsbKey::Kind::Network;
    }
#if CDP_OS_WINDOWS
    std::error_code ec;
    const fs::path root = folder.root_path();
    if (!root.empty() && GetDriveTypeW(root.c_str()) == DRIVE_REMOTE) {
        return UsbKey::Kind::Network;
    }
#else
    struct statfs info {};
    if (statfs(folder.c_str(), &info) == 0) {
        constexpr unsigned long kCifs = 0xFF534D42UL;
        constexpr unsigned long kSmb2 = 0xFE534D42UL;
        constexpr unsigned long kNfs = 0x6969UL;
        const auto type = static_cast<unsigned long>(info.f_type);
        if (type == kCifs || type == kSmb2 || type == kNfs) {
            return UsbKey::Kind::Network;
        }
    }
#endif
    return UsbKey::Kind::LocalFolder;
}

std::string keyIdForFolder(const fs::path& folder) {
    // Purement lexical : jamais d'accès au système de fichiers, qui bloquerait sur un
    // partage perdu (le démarrage ne doit pas attendre, ENF-09)
    std::string text = cdp::pathToUtf8(folder.lexically_normal());
    while (text.size() > 1 && (text.back() == '/' || text.back() == '\\')) {
        text.pop_back();
    }
#if CDP_OS_WINDOWS
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
    // FNV-1a 64 bits : stable et sans dépendance
    uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    char out[24];
    std::snprintf(out, sizeof(out), "v%016llx", static_cast<unsigned long long>(hash));
    return out;
}

std::string defaultFolderLabel(const fs::path& folder) {
    fs::path name = folder.filename();
    if (name.empty()) {
        name = folder.parent_path().filename();     // « /a/b/ »
    }
    const std::string label = cdp::pathToUtf8(name.empty() ? folder : name);
    return label.empty() ? cdp::pathToUtf8(folder) : label;
}

namespace {

// Une vérification abandonnée par le délai continue dans son fil jusqu'à la fin de
// l'appel système. Tant qu'elle dure, le même dossier n'est pas vérifié à nouveau
struct ProbeRegistry {
    std::mutex mutex;
    std::set<std::string> inFlight;
};

struct ProbeState {
    std::mutex mutex;
    std::condition_variable done;
    bool finished{false};
    bool ok{false};
};

class FolderProbe : public IFolderProbe {
public:
    bool probe(const fs::path& folder, int timeoutMs) override {
        const std::string key = cdp::pathToUtf8(folder);
        {
            std::lock_guard<std::mutex> lock(registry_->mutex);
            if (!registry_->inFlight.insert(key).second) {
                return false;                       // un contrôle précédent n'est pas revenu
            }
        }
        auto state = std::make_shared<ProbeState>();
        auto registry = registry_;
        std::thread([state, registry, folder, key] {
            std::error_code ec;
            bool ok = fs::is_directory(folder, ec) && !ec;
            if (ok) {
                fs::directory_iterator it(folder, ec);      // lecture réelle
                ok = !ec;
            }
            {
                std::lock_guard<std::mutex> lock(registry->mutex);
                registry->inFlight.erase(key);
            }
            std::lock_guard<std::mutex> lock(state->mutex);
            state->ok = ok;
            state->finished = true;
            state->done.notify_all();
        }).detach();
        std::unique_lock<std::mutex> lock(state->mutex);
        state->done.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                             [&] { return state->finished; });
        return state->finished && state->ok;
    }

private:
    std::shared_ptr<ProbeRegistry> registry_ = std::make_shared<ProbeRegistry>();
};

} // namespace

std::unique_ptr<IFolderProbe> makeFolderProbe() {
    return std::make_unique<FolderProbe>();
}

} // namespace cdpusb
