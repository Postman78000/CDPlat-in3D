#include "radio_setup.h"

#include "files.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "core/platform_paths.h"
#include "src/runtime_log.h"

#include <cstdlib>

namespace webradio {

std::filesystem::path stateDirectory() {
    const char* chosen = std::getenv("CDPLAT_IN3D_STATE_DIR");
    return chosen && *chosen ? cdp::pathFromUtf8(chosen) : cdp::cacheDir();
}

std::filesystem::path adoptStateFile(const std::filesystem::path& legacy,
                                     const std::filesystem::path& file) {
    std::error_code code;
    if (std::filesystem::exists(file, code) || !std::filesystem::exists(legacy, code)) {
        return file;
    }
    std::string content;
    if (readFile(legacy, content) && writeFileAtomic(file, content)) {
        return file;
    }
    runtime_log::warningf("tuner : mémoires non déplacées vers %s",
                          cdp::pathToUtf8(file).c_str());
    return legacy;
}

RadioSetup loadRadioSetup(const std::filesystem::path& executableDir,
                          const std::string& facade, const std::string& finish) {
    RadioSetup setup;
    setup.stateDir = stateDirectory();
    const char* chosen = std::getenv("CDPLAT_IN3D_STATE_DIR");
    if (!chosen || !*chosen) {
        const std::filesystem::path name = std::filesystem::path("webradio") / "etat.json";
        setup.stateFile = adoptStateFile(cdp::cacheDir() / name, cdp::settingsDir() / name);
    }
    if (const char* server = std::getenv("CDPLAT_IN3D_RADIO_SERVER")) {
        setup.directoryServer = server;
    }
    const std::string content = cdpack::sharedText("appareils/tuner/standard.json");
    if (!content.empty()) {
        std::string error;
        if (parseEngineConfig(content, setup.config, error)) {
            setup.layoutJson = content;
        } else {
            runtime_log::warningf("tuner : %s", error.c_str());
        }
    }
    std::string installed;
    if (readFile(installedRadioFile(executableDir), installed)) {
        setup.choices = parseInstallChoices(installed);
    }
    // Options : mêmes règles que le fichier, une valeur invalide est ignorée
    const InstallChoices requested =
        parseInstallChoices("facade=" + facade + "\nfinition=" + finish);
    if (!facade.empty() && requested.facade == (facade[0] - '0')) {
        setup.choices.facade = requested.facade;
    }
    if (!finish.empty() && requested.finish == finish) {
        setup.choices.finish = finish;
    }
    return setup;
}

std::unique_ptr<RadioEngine> makeRadioEngine(const RadioSetup& setup) {
    RadioEngine::Options options;
    options.cacheDir =
        (setup.stateDir.empty() ? cdp::cacheDir() : setup.stateDir) / "webradio";
    options.stateFile = setup.stateFile;
    if (!setup.directoryServer.empty()) {
        options.mirrors = [server = setup.directoryServer] {
            return std::vector<std::string>{server};
        };
    }
    options.config = setup.config;
    options.choices = setup.choices;
    options.decoderMessages = setup.decoderMessages;
    return std::make_unique<RadioEngine>(std::move(options));
}

} // namespace webradio
