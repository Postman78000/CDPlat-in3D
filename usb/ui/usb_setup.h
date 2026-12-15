#pragma once

// Assemblage des services réels du lecteur USB : base, moteur audio sur le périphérique
// du système, surveillance des clés, sélecteur de dossier. Un seul objet qui les possède
// tous et les détruit dans le bon ordre

#include "usb_controller.h"

#include <memory>
#include <string>

namespace cdpusb {

class UsbRuntime {
public:
    // nullptr : la base est inutilisable ; `error` en donne la cause
    // `decoderMessages` : contenu de messages_decodeurs.json (popup du décodeur AAC)
    static std::unique_ptr<UsbRuntime> create(std::string& error, const std::string& decoderMessages = {});
    ~UsbRuntime();

    UsbController& controller() { return *controller_; }
    SourceManager& sources() { return *sources_; }
    AudioEngine& engine() { return *engine_; }
    Store& store() { return *store_; }
    // Réglages lus au démarrage (animations, sons d'interface)
    const UsbSettings& settings() const { return services_.settings; }
    // Avertissements de lecture des réglages
    const std::vector<std::string>& warnings() const { return warnings_; }

    // Avant start() : sélecteur de dossier de l'hôte à la place de celui du système (interface sans bureau)
    void setFolderPicker(std::unique_ptr<IFolderPicker> picker) {
        picker_ = std::move(picker);
        services_.picker = picker_.get();
    }

    // Avant start() : égaliseur choisi d'après le genre de l'album
    void followAlbumGenre() { services_.autoEqualizer = true; }
    // Raccorde les hooks de l'hôte puis lance la surveillance des clés
    void start(UsbHooks hooks);

private:
    UsbRuntime() = default;

    std::unique_ptr<Store> store_;
    std::unique_ptr<AudioEngine> engine_;
    std::unique_ptr<SourceManager> sources_;
    std::unique_ptr<IFolderPicker> picker_;
    std::unique_ptr<UsbController> controller_;
    std::vector<std::string> warnings_;
    UsbServices services_;
};

} // namespace cdpusb
