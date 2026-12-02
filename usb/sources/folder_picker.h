#pragma once

// IFolderPicker : sélecteur de dossier natif du bouton Source (EF-SRC-05)

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace cdpusb {

class IFolderPicker {
public:
    virtual ~IFolderPicker() = default;
    // Ouvre le sélecteur du système et attend le choix. nullopt : annulé ou
    // indisponible. Bloquant : jamais depuis le fil de rendu
    virtual std::optional<std::filesystem::path> pick(const std::string& title) = 0;
    // false : aucun sélecteur sur cette machine (la saisie du chemin reste possible
    // par le fichier de réglages)
    virtual bool available() const = 0;
};

// Sélecteur du système courant (usb/platform/win32 ou linux)
std::unique_ptr<IFolderPicker> makeFolderPicker();

} // namespace cdpusb
