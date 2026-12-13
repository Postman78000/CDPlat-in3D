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
    // Ancien fichier des mémoires et de l'état du tuner (versions d'avant la base unique, issue
    // #26) : importé une fois dans la base, puis laissé en place ;
    // vide : stateDir/webradio/etat.json (tests, diagnostic, Android)
    std::filesystem::path stateFile;
};

// Dossier des états de la mini-chaîne : CDPLAT_IN3D_STATE_DIR, sinon le cache
std::filesystem::path stateDirectory();

// Reprend une fois dans `file` l'état laissé dans `legacy` par les versions précédentes.
// Rend le fichier à utiliser : `legacy` si la copie échoue
std::filesystem::path adoptStateFile(const std::filesystem::path& legacy,
                                     const std::filesystem::path& file);

// `facade` et `finish` : valeurs des options ou des variables d'environnement,
// vides si absentes. Une valeur invalide est ignorée
RadioSetup loadRadioSetup(const std::filesystem::path& executableDir,
                          const std::string& facade, const std::string& finish);

// Moteur réel : cache de l'application, réseau et périphérique audio
std::unique_ptr<RadioEngine> makeRadioEngine(const RadioSetup& setup);

} // namespace webradio
