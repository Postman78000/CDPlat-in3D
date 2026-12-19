#ifndef CD_TOC_HPP
#define CD_TOC_HPP

// Table des matières d'un CD et calculs communs à tous les backends

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

using cdp_lsn_t = int32_t;

constexpr int kCdSectorBytes = 2352;        // secteur CD-DA brut
constexpr int kCdSectorsPerSecond = 75;
constexpr int kCdMsfOffset = 150;           // pré-gap de 2 s (MusicBrainz)

struct TocTrack {
    int number;
    cdp_lsn_t firstLsn;
    cdp_lsn_t lastLsn;
    bool audio;
};

struct Toc {
    int first{0};
    int last{0};
    cdp_lsn_t leadout{0};
    std::vector<TocTrack> tracks;
};

struct MusicBrainzToc {
    int firstTrack{0};
    int lastTrack{0};
    std::vector<int> offsets;   // LSN + 150
    int leadoutOffset{0};       // LSN + 150
};

namespace cd_toc {

// Écart entre la dernière piste audio et la session de données d'un CD « enrichi » ou protégé
constexpr cdp_lsn_t kSessionGapSectors = 11400;

// Pistes lisibles, numérotées à partir de 1. Une piste de données lue comme de l'audio ferait un
// bruit violent : elle est écartée, et l'écart entre sessions est retiré de la piste qui la précède
inline std::vector<TocTrack> audioTracks(const Toc& toc) {
    std::vector<TocTrack> out;
    for (size_t i = 0; i < toc.tracks.size(); ++i) {
        TocTrack track = toc.tracks[i];
        if (!track.audio) {
            continue;
        }
        if (i + 1 < toc.tracks.size() && !toc.tracks[i + 1].audio) {
            const cdp_lsn_t end = toc.tracks[i + 1].firstLsn - kSessionGapSectors - 1;
            if (end > track.firstLsn && end < track.lastLsn) {
                track.lastLsn = end;
            }
        }
        track.number = static_cast<int>(out.size()) + 1;
        out.push_back(track);
    }
    return out;
}

// Durée de chaque piste en secondes
inline std::vector<int> trackDurations(const Toc& toc) {
    std::vector<int> durations;
    durations.reserve(toc.tracks.size());
    for (const TocTrack& track : toc.tracks) {
        const bool valid = track.firstLsn >= 0 && track.lastLsn >= track.firstLsn;
        durations.push_back(valid ? (track.lastLsn - track.firstLsn + 1) / kCdSectorsPerSecond : 0);
    }
    return durations;
}

// Identifiant de type CDDB (calcul historique du projet, conservé à l'identique)
inline std::string cddbDiscId(const Toc& toc) {
    if (toc.tracks.empty()) {
        return std::string();
    }
    unsigned int checksum = 0;
    for (const TocTrack& track : toc.tracks) {
        checksum += static_cast<unsigned int>(track.firstLsn / kCdSectorsPerSecond) % 256;
    }
    const unsigned int totalTime =
        static_cast<unsigned int>(toc.tracks.back().lastLsn / kCdSectorsPerSecond);
    const unsigned int discId =
        (checksum << 24) | (totalTime << 8) | static_cast<unsigned int>(toc.tracks.size());

    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%08x", discId);
    return std::string(buffer);
}

inline MusicBrainzToc musicBrainzToc(const Toc& toc) {
    MusicBrainzToc out;
    if (toc.tracks.empty()) {
        return out;
    }
    out.firstTrack = toc.first;
    out.lastTrack = toc.last;
    out.offsets.reserve(toc.tracks.size());
    for (const TocTrack& track : toc.tracks) {
        out.offsets.push_back(track.firstLsn + kCdMsfOffset);
    }
    out.leadoutOffset = toc.leadout + kCdMsfOffset;
    return out;
}

} // namespace cd_toc

#endif // CD_TOC_HPP
