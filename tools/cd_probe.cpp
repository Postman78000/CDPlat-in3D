// Diagnostic du lecteur de CD, en lecture seule et sans sortie audio.
// Usage : cd_probe [périphérique] [--musicbrainz]
#include "../src/CDDrive.hpp"
#include "../src/MusicBrainzClient.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
// Écart moyen entre échantillons voisins d'un même canal. Un signal audio est
// continu : lu avec les octets inversés, il ressemble à du bruit.
double roughness(const std::vector<unsigned char>& data, bool swapped) {
    double total = 0.0;
    size_t count = 0;
    for (size_t i = 0; i + 5 < data.size(); i += 4) {
        const auto sample = [&](size_t offset) {
            const unsigned int low = data[offset + (swapped ? 1 : 0)];
            const unsigned int high = data[offset + (swapped ? 0 : 1)];
            return static_cast<int>(static_cast<int16_t>(static_cast<uint16_t>(low | (high << 8))));
        };
        total += std::abs(sample(i + 4) - sample(i));
        ++count;
    }
    return count ? total / static_cast<double>(count) : 0.0;
}
}

int main(int argc, char* argv[]) {
    const char* requested = nullptr;
    bool online = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--musicbrainz") == 0) {
            online = true;
        } else {
            requested = argv[i];
        }
    }

    const std::string device = CDDrive::resolveDevicePath(requested);
    CDDrive drive;
    std::printf("Peripherique : %s\n", device.c_str());
    std::printf("Media        : %s\n", drive.hasMedia(device.c_str()) ? "present" : "absent");
    if (!drive.open(device.c_str())) {
        std::printf("Ouverture impossible (voir runtime.log)\n");
        return 1;
    }

    const std::vector<int> durations = drive.getTrackDurations();
    std::printf("Pistes       : %d\n", drive.getTrackCount());
    for (int track = 1; track <= drive.getTrackCount(); ++track) {
        const int seconds = durations[static_cast<size_t>(track - 1)];
        std::printf("  %2d  LSN %6d..%6d  %d:%02d\n", track,
                    static_cast<int>(drive.getTrackFirstSector(track)),
                    static_cast<int>(drive.getTrackLastSector(track)), seconds / 60, seconds % 60);
    }

    const std::string discId = MusicBrainzClient::calculateDiscId(drive.getMusicBrainzToc());
    std::printf("CDDB         : %s\n", drive.getDiscId().c_str());
    std::printf("MusicBrainz  : %s\n", discId.c_str());

    // 4 secondes au milieu de la première piste
    constexpr int kSectors = 300;
    const cdp_lsn_t first = drive.getTrackFirstSector(1);
    const cdp_lsn_t middle = first + (drive.getTrackLastSector(1) - first) / 2;
    std::vector<unsigned char> audio(static_cast<size_t>(kSectors) * kCdSectorBytes);
    const int read = drive.readSector(audio.data(), middle, kSectors);
    std::printf("Lecture      : %d/%d secteurs a partir du LSN %d\n", read, kSectors,
                static_cast<int>(middle));
    if (read == kSectors) {
        const double native = roughness(audio, false);
        const double swapped = roughness(audio, true);
        std::printf("Ordre octets : S16LE=%.0f  inverse=%.0f  -> %s\n", native, swapped,
                    native == 0.0 && swapped == 0.0 ? "silence, indetermine"
                    : native < swapped              ? "S16LE correct"
                                                    : "OCTETS INVERSES");
    }

    if (online) {
        MusicBrainzClient client;
        const MusicBrainzDiscInfo info = client.queryDiscInfo(discId);
        if (info.found) {
            std::printf("Album        : %s - %s (%zu titres)\n", info.artist.c_str(),
                        info.album.c_str(), info.trackTitles.size());
        } else {
            std::printf("Album        : non trouve\n");
        }
    }
    return read == kSectors ? 0 : 1;
}
