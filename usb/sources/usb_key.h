#pragma once

// Une « clé » est une racine de fichiers : clé USB physique, dossier local ou
// partage réseau monté par le système (§4). Hors de SourceManager, le reste de
// l'application ne distingue pas les trois types

#include <filesystem>
#include <string>

namespace cdpusb {

struct UsbKey {
    enum class Kind { Physical, LocalFolder, Network };

    std::string id;          // physique : numéro de série du volume ou UUID ; virtuelle : hash du chemin
    std::string label;       // nom du volume ou nom du dossier, en UTF-8
    std::filesystem::path root;
    Kind kind{Kind::Physical};
    bool online{true};       // accessible en ce moment

    bool isVirtual() const { return kind != Kind::Physical; }
};

} // namespace cdpusb
