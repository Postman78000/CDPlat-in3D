// Service de ressources partagé par les appareils (EF-LOAD-02, EF-LOAD-03)
#include "plugins/common/ui_pack/ui_pack.h"

#include "core/platform_paths.h"
#include "plugins/common/ui_pack/messages.h"
#include "ui_pack_pubkey.h"

#include <cstdlib>
#include <map>
#include <mutex>

#ifndef CDP_PROGRAM_VERSION
#define CDP_PROGRAM_VERSION ""
#endif

namespace cdpack {

namespace {

std::mutex sharedMutex;
std::shared_ptr<UiResources> shared;
std::vector<std::string> sharedFailures;
std::vector<std::shared_ptr<UiResources>> retired;
bool attempted = false;

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

} // namespace

std::shared_ptr<UiResources> openDefault(std::vector<std::string>& errors, const OpenOptions* base) {
    OpenOptions options;
    if (base) {
        options.generation = base->generation;
    }
    options.publicKey = kCompiledPublicKey;
    options.programVersion = CDP_PROGRAM_VERSION;
    // Langue : --lang, puis CDPLAT_IN3D_LANG (dans open), puis réglage d'installation, puis système
    options.language = preferredLanguage();
    options.fallbackLanguages = {installedLanguage(), systemLanguage()};

    const std::string folder = environment("CDPLAT_IN3D_UI_SOURCE");
    if (!folder.empty()) {
        OpenOptions source;
        source.language = options.language;
        source.fallbackLanguages = options.fallbackLanguages;
        source.generation = options.generation;
        return UiResources::open(cdp::pathFromUtf8(folder), source, errors);
    }
    const std::string chosen = environment("CDPLAT_IN3D_UI_PACK");
    if (!chosen.empty()) {
        return UiResources::open(cdp::pathFromUtf8(chosen), options, errors);
    }
    std::error_code ec;
    for (const std::filesystem::path& candidate :
         {cdp::executableDir() / "interface.cdpack",
          // Linux installé : <préfixe>/bin/cdplayer et <préfixe>/share/cdplat-in3d/ (paquet Debian : /usr/local)
         cdp::executableDir().parent_path() / "share" / "cdplat-in3d" / "interface.cdpack",
         std::filesystem::path("/usr/share/cdplat-in3d/interface.cdpack")}) {
        if (std::filesystem::is_regular_file(candidate, ec)) {
            return UiResources::open(candidate, options, errors);
        }
    }
    errors.push_back("interface.cdpack : introuvable à côté de l'exécutable (" +
                     cdp::pathToUtf8(cdp::executableDir()) + ")");
    return nullptr;
}

std::shared_ptr<UiResources> sharedResources() {
    std::lock_guard<std::mutex> lock(sharedMutex);
    if (!shared && !attempted) {
        attempted = true;
        sharedFailures.clear();
        shared = openDefault(sharedFailures);
    }
    return shared;
}

void setSharedResources(std::shared_ptr<UiResources> resources) {
    std::lock_guard<std::mutex> lock(sharedMutex);
    shared = std::move(resources);
    attempted = true;
}

bool reloadSharedResources(std::vector<std::string>& errors) {
    uint64_t generation = 1;
    {
        std::lock_guard<std::mutex> lock(sharedMutex);
        if (shared) {
            generation = shared->generation() + 1;
        }
    }
    OpenOptions overrides;
    overrides.generation = generation;
    std::shared_ptr<UiResources> fresh = openDefault(errors, &overrides);
    if (!fresh) {
        return false;
    }
    std::lock_guard<std::mutex> lock(sharedMutex);
    // L'ancien service n'est jamais libéré : un nouveau ne peut pas prendre sa place en mémoire et se
    // faire passer pour lui dans les caches indexés par adresse (usage de développement, quelques Ko)
    if (shared) {
        retired.push_back(shared);
    }
    shared = std::move(fresh);
    attempted = true;
    sharedFailures.clear();
    return true;
}

std::vector<std::string> sharedErrors() {
    std::lock_guard<std::mutex> lock(sharedMutex);
    return sharedFailures;
}

std::string sharedText(std::string_view logicalPath) {
    const std::shared_ptr<UiResources> resources = sharedResources();
    Bytes data;
    std::string error;
    if (!resources || !resources->bytes(logicalPath, data, error)) {
        return {};
    }
    return std::string(data.begin(), data.end());
}

const std::string& sharedTextRef(const std::string& logicalPath) {
    struct Cached {
        const UiResources* owner{nullptr};
        std::string text;
    };
    static std::mutex cacheMutex;
    static std::map<std::string, Cached> cache;
    const std::shared_ptr<UiResources> resources = sharedResources();
    std::lock_guard<std::mutex> lock(cacheMutex);
    Cached& entry = cache[logicalPath];
    if (entry.owner != resources.get()) {
        entry.owner = resources.get();
        entry.text = sharedText(logicalPath);
    }
    return entry.text;
}

} // namespace cdpack
