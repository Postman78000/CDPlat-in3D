#pragma once

// Message affiché quand aucun décodeur AAC n'est disponible (§3.14). Les textes
// viennent de messages_decodeurs.json, pour suivre les noms de paquets sans
// recompiler ; des textes de repli sont intégrés

#include <string>
#include <vector>

namespace webradio {

struct SystemInfo {
    bool windows{false};
    bool windowsN{false};
    std::string distro;        // ID de /etc/os-release
    std::string distroLike;    // ID_LIKE
};

SystemInfo detectSystem();
SystemInfo parseOsRelease(const std::string& content);

// Lignes de la popup ; `messagesJson` vide ou invalide : textes intégrés
std::vector<std::string> decoderHelp(const SystemInfo& system, const std::string& messagesJson);

} // namespace webradio
