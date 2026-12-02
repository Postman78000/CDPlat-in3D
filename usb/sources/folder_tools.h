#pragma once

// Outils des clés virtuelles : type d'un dossier (local ou réseau), identifiant
// stable, contrôle de disponibilité avec délai (EF-SRC-05 à 07, 14)

#include "usb_key.h"

#include <filesystem>
#include <memory>
#include <string>

namespace cdpusb {

// Réseau : chemin UNC ou lecteur réseau (Windows) ; CIFS, SMB, NFS ou GVFS (Linux)
// (EF-SRC-06). Sinon dossier local
UsbKey::Kind classifyFolder(const std::filesystem::path& folder);

// Décision sur le seul texte du chemin : UNC, « \\?\UNC\ », « /run/user/<n>/gvfs »
bool looksLikeNetworkPath(const std::string& utf8Path);

// Identifiant d'une clé virtuelle : empreinte du chemin canonique (sans casse sous
// Windows). Stable d'un lancement à l'autre
std::string keyIdForFolder(const std::filesystem::path& folder);

// Nom affiché par défaut : nom du dossier, sinon le chemin
std::string defaultFolderLabel(const std::filesystem::path& folder);

class IFolderProbe {
public:
    virtual ~IFolderProbe() = default;
    // true : le dossier existe et se lit. Ne bloque jamais plus de `timeoutMs` : un
    // accès réseau qui ne revient pas est abandonné (EF-SRC-07)
    virtual bool probe(const std::filesystem::path& folder, int timeoutMs) = 0;
};

std::unique_ptr<IFolderProbe> makeFolderProbe();

} // namespace cdpusb
