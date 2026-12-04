#pragma once

// Dossier source d'interface minimal pour les tests du pack (J1)

#include "plugins/common/ui_pack/ui_pack.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace uifixture {

namespace fs = std::filesystem;

inline void writeText(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out << text;
}

inline std::string readText(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// Dossier de travail unique, vidé à la création
inline fs::path freshDir(const std::string& name) {
    const fs::path dir = fs::temp_directory_path() / ("cdpack_test_" + name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

inline const std::string kPng = std::string("\x89PNG\r\n\x1a\n", 8) + std::string(300, 'x') +
                                "contenu-d-image-pour-les-tests";

inline const char* kManifest = R"({
  "format": 1,
  "nom": "Essai",
  "langues": ["fr", "en"],
  "langue_par_defaut": "fr",
  "entrees": {
    "commun": ["commun/camera.json"],
    "cd": {"standard": "appareils/cd/standard.json"}
  }
})";

// Arborescence valide : 2 entrées, 2 langues, 1 image
inline void makeTree(const fs::path& root) {
    writeText(root / "manifest.json", kManifest);
    writeText(root / "commun/camera.json", R"({"champ_deg": 20, "texture": "images/t.png"})");
    writeText(root / "appareils/cd/standard.json",
              R"({"elements": [{"id": "volume", "texte": "@commun.volume"}]})");
    writeText(root / "messages/fr.json",
              R"({"_commentaire": "ref", "commun.volume": "VOLUME", "cd.pistes": "{n} pistes"})");
    writeText(root / "messages/en.json",
              R"({"commun.volume": "VOLUME", "cd.pistes": "{n} tracks"})");
    writeText(root / "images/t.png", kPng);
    writeText(root / "polices/LICENSE.txt", "licence");
}

inline bool anyContains(const std::vector<std::string>& lines, const std::string& part) {
    for (const auto& line : lines) {
        if (line.find(part) != std::string::npos) {
            return true;
        }
    }
    return false;
}

} // namespace uifixture
