#pragma once

// Lecture de /proc/self/mountinfo (EF-SRC-02). L'analyse est du texte pur : elle se
// teste sur tous les systèmes

#include <string>
#include <vector>

namespace cdpusb {

struct MountEntry {
    int id{0};
    int parent{0};
    std::string device;      // « 8:17 »
    std::string root;
    std::string mountPoint;  // séquences octales (\040) décodées
    std::string fsType;      // « vfat », « cifs », « fuse.gvfsd-fuse »…
    std::string source;      // « /dev/sdb1 », « //serveur/partage »
};

std::vector<MountEntry> parseMountInfo(const std::string& text);

} // namespace cdpusb
