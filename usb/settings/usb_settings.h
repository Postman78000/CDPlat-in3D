#pragma once

// Réglages de l'utilisateur du lecteur USB : `usb.json` (§11.3, ENF-12). Le fichier
// est écrit de façon atomique ; une valeur absente ou invalide donne la valeur par
// défaut, avec un avertissement

#include <filesystem>
#include <string>
#include <vector>

namespace cdpusb {

// Nombre maximal de clés virtuelles (EF-SRC-07)
constexpr size_t kMaxVirtualKeys = 8;

struct VirtualKeyEntry {
    std::string path;    // UTF-8
    std::string name;    // nom affiché ; vide : nom du dossier
    bool operator==(const VirtualKeyEntry& o) const { return path == o.path && name == o.name; }
};

struct UsbSettings {
    std::string contact;                         // adresse pour MusicBrainz (EF-COV-10)
    std::vector<VirtualKeyEntry> virtualKeys;
    std::string replayGain{"auto"};              // auto, piste, album, arret
    float preampDb{0.0f};                        // -15 à +15
    float untaggedDb{-6.0f};                     // -15 à 0
    bool localCovers{true};
    bool uiSounds{true};
    bool animations{true};
};

// Emplacements (ENF-12). CDPLAT_IN3D_STATE_DIR remplace les réglages et le dossier de données
// (tests, diagnostic)
std::filesystem::path usbSettingsFile();
// Base unique de l'utilisateur, dans le dossier de données persistant (issue #26)
std::filesystem::path usbDatabaseFile();
// Ancien emplacement de la base du lecteur USB (dossier de cache), recopié à la première ouverture
std::filesystem::path usbLegacyDatabaseFile();

struct LoadedSettings {
    UsbSettings settings;
    std::vector<std::string> warnings;
    bool found{false};
};

LoadedSettings loadSettings(const std::filesystem::path& file);

// Réglages posés par l'installeur : usb.conf, lignes « clé=valeur », « # » pour un commentaire
// (ENF-12, EF-INST-01). Seul `contact=` est lu ; il sert quand usb.json n'en donne pas
struct InstallerConf {
    bool found{false};          // le fichier existe : l'installeur a demandé l'adresse, même vide
    std::string contact;
};
// Windows : dossier du programme ; Linux : /etc/cdplat-in3d/ ; CDPLAT_IN3D_STATE_DIR le remplace
std::filesystem::path usbInstallerFile();
InstallerConf loadInstallerConf(const std::filesystem::path& file);
// Cache des pochettes : celui de l'application, ou « cache » sous CDPLAT_IN3D_STATE_DIR
std::filesystem::path usbCoverCacheDir();
// Écriture atomique : fichier temporaire puis renommage. false : impossible
bool saveSettings(const std::filesystem::path& file, const UsbSettings& settings);

} // namespace cdpusb
