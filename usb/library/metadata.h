#pragma once

// Métadonnées d'une piste : étiquettes lues, puis valeurs résolues avec leur
// source et leur confiance (§6)

#include <cstdint>
#include <string>
#include <vector>

namespace cdpusb {

// Où une valeur a été trouvée
enum class Source : int {
    None = 0,
    Tag = 1,        // étiquette du fichier : confiance 100
    Folder = 2,     // nom du dossier : 70
    File = 3,       // nom du fichier : 50
    Fallback = 4,   // valeur de repli : 0
    Coherence = 5   // déduite des autres pistes de l'album (EF-ID-06) : 80
};

// Niveaux de confiance (EF-ID-01, 02, 04, 06)
constexpr int kConfidenceTag = 100;
constexpr int kConfidenceFolder = 70;
constexpr int kConfidenceFile = 50;
constexpr int kConfidenceCoherence = 80;

constexpr const char* kUnknownArtist = "Artiste inconnu";
constexpr const char* kVariousArtists = "Artistes divers";

struct TextField {
    std::string value;
    Source source{Source::None};
    int confidence{0};
};

struct NumberField {
    int value{0};          // 0 : inconnu
    Source source{Source::None};
    int confidence{0};
};

// Étiquettes lues dans le fichier (texte UTF-8 ; vide ou 0 : absent)
struct RawTags {
    std::string title;
    std::string artist;
    std::string albumArtist;
    std::string album;
    std::string genre;
    int track{0};
    int disc{0};
    int year{0};
    double duration{0};    // secondes, lue dans le fichier audio ; 0 : inconnue
    bool operator==(const RawTags& o) const {
        return title == o.title && artist == o.artist && albumArtist == o.albumArtist &&
               album == o.album && genre == o.genre && track == o.track && disc == o.disc &&
               year == o.year && duration == o.duration;
    }
};

struct ResolverFile {
    std::string relPath;   // UTF-8, séparateur « / », depuis la racine de la clé
    RawTags tags;
};

struct ResolvedTrack {
    std::string relPath;
    std::string albumDir;  // dossier de l'album (un dossier de disque est remonté)
    TextField albumArtist;
    TextField artist;
    TextField album;
    TextField title;
    TextField genre;
    NumberField track;
    NumberField disc;
    NumberField year;
    double duration{0};
};

} // namespace cdpusb
