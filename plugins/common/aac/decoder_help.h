#pragma once

// Message affiché quand aucun décodeur AAC n'est disponible (§3.14). Les textes
// viennent des clés decodeurs.* de messages/<langue>.json, pour suivre les noms de paquets sans
// recompiler

#include <string>
#include <vector>

namespace cdpaac {

struct SystemInfo {
    bool windows{false};
    bool windowsN{false};
    std::string distro;        // ID de /etc/os-release
    std::string distroLike;    // ID_LIKE
};

SystemInfo detectSystem();
SystemInfo parseOsRelease(const std::string& content);

// Lignes de la popup ; `messagesJson` vide ou invalide : textes des messages
std::vector<std::string> decoderHelp(const SystemInfo& system, const std::string& messagesJson);

} // namespace cdpaac
