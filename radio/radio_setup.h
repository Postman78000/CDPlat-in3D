#pragma once

// Réglages du tuner au démarrage : webradio.json et messages installés avec les
// ressources, choix de l'installation, puis options (§4.2, §7)

#include "config.h"
#include "radio_engine.h"

#include <filesystem>
#include <memory>
#include <string>

namespace webradio {

struct RadioSetup {
    EngineConfig config;
    InstallChoices choices;
    std::string layoutJson;        // vide : mise en page intégrée
    std::string decoderMessages;
    // Vides : cache de l'application et serveurs de Radio Browser. Remplacés par
    // CDPLAT_IN3D_STATE_DIR et CDPLAT_IN3D_RADIO_SERVER (tests, diagnostic)
    std::filesystem::path stateDir;
    std::string directoryServer;
};

// Dossier des états de la mini-chaîne : CDPLAT_IN3D_STATE_DIR, sinon le cache
std::filesystem::path stateDirectory();

// `webRoot` : dossier des ressources ; `facade` et `finish` : valeurs des
// options ou des variables d'environnement, vides si absentes. Une valeur
// invalide est ignorée
RadioSetup loadRadioSetup(const std::filesystem::path& webRoot,
                          const std::filesystem::path& executableDir,
                          const std::string& facade, const std::string& finish);

// Moteur réel : cache de l'application, réseau et périphérique audio
std::unique_ptr<RadioEngine> makeRadioEngine(const RadioSetup& setup);

} // namespace webradio
