// Point d'entrée d'Android (cahier des charges Android, EF-AND-02 et EF-AND-12).
//
// SDLActivity charge libmain.so puis appelle SDL_main sur un fil à part. L'interface unifiée, le tuner
// et le lecteur USB sont liés statiquement : il n'y a ni plugin à chercher ni lecteur de CD. Les chemins
// de l'application sont fixés par variables d'environnement, que le code commun lit déjà
// (CDPLAT_IN3D_STATE_DIR, CDPLAT_IN3D_UI_PACK, XDG_CACHE_HOME).

#include "core/plugin_interface.h"
#include "core/platform_env.h"
#include "core/system_certificates.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <android/log.h>

// Fournis par l'interface unifiée, liée statiquement (plugins/host_style/style_host.cpp)
extern "C" IInterfacePlugin* createPlugin();
extern "C" void destroyPlugin(IInterfacePlugin* plugin);

namespace fs = std::filesystem;

namespace {

constexpr const char* kTag = "CDPlat-in3D";

void logError(const std::string& text) {
    __android_log_print(ANDROID_LOG_ERROR, kTag, "%s", text.c_str());
}

void logInfo(const std::string& text) {
    __android_log_print(ANDROID_LOG_INFO, kTag, "%s", text.c_str());
}

// Moteur sans lecteur de CD : les appareils du tuner et de l'USB ont leur propre moteur et ne
// demandent à celui-ci que l'interface (volume, Bluetooth, événements)
class NoDiscEngine : public IPlayerEngine {
public:
    void executeCommand(char) override {}
    bool isCDInitialized() const override { return false; }
    bool isPlaying() const override { return false; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 0; }
    void setEventCallback(std::function<void(const PlayerEvent&)>) override {}
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    unsigned capabilities() const override { return CAP_AUDIO; }
};

// Copie un fichier des assets de l'APK vers le stockage interne. SDL_IOFromFile lit d'abord le
// fichier du même nom s'il existe : la copie précédente est retirée avant la lecture, sinon une
// mise à jour de l'APK relirait l'ancien pack (EF-AND-04)
bool copyAsset(const char* asset, const fs::path& target) {
    std::error_code ec;
    fs::remove(target, ec);
    size_t size = 0;
    void* data = SDL_LoadFile(asset, &size);
    if (!data) {
        logError(std::string("Asset introuvable : ") + asset + " (" + SDL_GetError() + ")");
        return false;
    }
    FILE* out = std::fopen(target.string().c_str(), "wb");
    const bool ok = out && std::fwrite(data, 1, size, out) == size;
    if (out) {
        std::fclose(out);
    }
    if (!ok) {
        logError("Copie impossible vers " + target.string());
    }
    SDL_free(data);
    return ok;
}

// Styles de l'APK vers le stockage interne : les assets ne se listent pas, liste.txt les nomme.
// La copie est refaite à chaque démarrage, une mise à jour de l'APK est ainsi prise en compte
bool copyStyles(const fs::path& target) {
    std::error_code ec;
    fs::remove_all(target, ec);
    size_t size = 0;
    void* data = SDL_LoadFile("styles/liste.txt", &size);
    if (!data) {
        logError("Asset introuvable : styles/liste.txt");
        return false;
    }
    std::istringstream list(std::string(static_cast<const char*>(data), size));
    SDL_free(data);
    for (std::string name; std::getline(list, name);) {
        if (!name.empty() && name.back() == '\r') {
            name.pop_back();
        }
        if (name.empty()) {
            continue;
        }
        fs::create_directories((target / name).parent_path(), ec);
        if (!copyAsset(("styles/" + name).c_str(), target / name)) {
            return false;
        }
    }
    return true;
}

} // namespace

int main(int, char*[]) {
    const char* internal = SDL_GetAndroidInternalStoragePath();
    const char* cache = SDL_GetAndroidCachePath();
    if (!internal || !cache) {
        logError("Stockage de l'application indisponible");
        return 1;
    }
    const fs::path files = internal;
    std::error_code ec;
    fs::create_directories(files / "state", ec);

    // Pack d'interface : copié des assets, puis lu comme sur bureau
    const fs::path pack = files / "interface.cdpack";
    if (!copyAsset("interface.cdpack", pack)) {
        return 1;
    }

    const fs::path styles = files / "styles";
    if (!copyStyles(styles)) {
        return 1;
    }

    cdp::setEnv("HOME", internal);
    cdp::setEnv("CDPLAT_IN3D_STYLES_DIR", styles.string().c_str());
    cdp::setEnv("XDG_CACHE_HOME", cache);
    cdp::setEnv("CDPLAT_IN3D_STATE_DIR", (files / "state").string().c_str());
    cdp::setEnv("CDPLAT_IN3D_UI_PACK", pack.string().c_str());
    // Certificats des flux https lus par FFmpeg : le magasin du système (noms hachés à
    // l'ancienne) n'est pas retrouvé par la recherche par répertoire d'OpenSSL 3. Ses
    // certificats sont donc réunis dans un fichier PEM, refait à chaque démarrage pour suivre
    // les mises à jour du système, que SSL_CERT_FILE désigne à FFmpeg
    {
        const std::string& bundle = cdp::systemCertificateBundle();
        const fs::path bundleFile = fs::path(cache) / "cacerts.pem";
        std::ofstream out(bundleFile, std::ios::binary | std::ios::trunc);
        if (!bundle.empty() && out.write(bundle.data(), static_cast<std::streamsize>(bundle.size()))) {
            out.close();
            cdp::setEnv("SSL_CERT_FILE", bundleFile.string().c_str());
        } else {
            logError("Magasin de certificats du système illisible : les flux https échoueront");
        }
    }
    cdp::setEnv("CDPLAT_IN3D_FULLSCREEN", "1");
    // Portrait et paysage (EF-AND-30) : l'écran suit le téléphone, verrou de rotation compris ;
    // le style choisit sa disposition selon la forme de la fenêtre
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight Portrait");

    NoDiscEngine engine;
    IInterfacePlugin* plugin = createPlugin();
    if (!plugin) {
        logError("Interface indisponible");
        return 1;
    }
    int code = 0;
    if (!plugin->initialize(&engine)) {
        logError("Initialisation de l'interface impossible");
        code = 1;
    } else {
        logInfo("Interface démarrée");
        code = plugin->runMainThread();
        plugin->shutdown();
    }
    destroyPlugin(plugin);
    return code;
}
