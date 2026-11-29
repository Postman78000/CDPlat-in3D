#include "CDDrive.hpp"
#include "MusicBrainzClient.hpp"
#include "Debug.hpp"
#include <cstdio>
#include <cstring>

CDDrive::CDDrive() : cdio_(nullptr), drive_(nullptr), track_count_(0) {
}

CDDrive::~CDDrive() {
    close();
}

bool CDDrive::open(const char* device) {
    char* msg = nullptr;
    
    cdio_ = cdio_open(device, DRIVER_UNKNOWN);
    if (!cdio_) {
        ERROR_PRINT("Failed to open device %s\n", device);
        return false;
    }
    
    cdio_set_speed(cdio_, 1);
    
    drive_ = cdio_cddap_identify_cdio(cdio_, CDDA_MESSAGE_LOGIT, &msg);
    if (!drive_) {
        ERROR_PRINT("Failed to identify drive\n");
        cdio_destroy(cdio_);
        cdio_ = nullptr;
        return false;
    }
    
    if (msg) {
    }
    
    cdio_cddap_verbose_set(drive_, CDDA_MESSAGE_LOGIT, CDDA_MESSAGE_LOGIT);
    drive_->b_swap_bytes = 1;
    
    if (cdio_cddap_open(drive_)) {
        ERROR_PRINT("Unable to open disc\n");
        cdio_cddap_close_no_free_cdio(drive_);
        drive_ = nullptr;
        cdio_destroy(cdio_);
        cdio_ = nullptr;
        return false;
    }
    
    track_count_ = cdio_get_num_tracks(cdio_);
    // INFO_PRINT("Disc opened, %d tracks found\n", track_count_);
    
    return true;
}

void CDDrive::close() {
    if (drive_) {
        cdio_cddap_close_no_free_cdio(drive_);
        drive_ = nullptr;
    }
    if (cdio_) {
        cdio_destroy(cdio_);
        cdio_ = nullptr;
    }
    track_count_ = 0;
}

void CDDrive::eject() {
    if (cdio_) {
        cdio_eject_media(&cdio_);
    } else {
    }
}

bool CDDrive::hasMedia(const char* device) const {
    // Try to open device temporarily to check for media
    CdIo_t* temp_cdio = cdio_open(device, DRIVER_UNKNOWN);
    if (!temp_cdio) {
        return false;  // Can't open device
    }
    
    // Check disc mode to see if there's a disc
    discmode_t disc_mode = cdio_get_discmode(temp_cdio);
    cdio_destroy(temp_cdio);
    
    // Return true if there's an audio CD or data CD
    return (disc_mode == CDIO_DISC_MODE_CD_DA || 
            disc_mode == CDIO_DISC_MODE_CD_DATA ||
            disc_mode == CDIO_DISC_MODE_CD_MIXED);
}

lsn_t CDDrive::getTrackFirstSector(int track) const {
    if (!drive_) {
        return (lsn_t)-1;
    }
    return cdio_cddap_track_firstsector(drive_, track);
}

lsn_t CDDrive::getTrackLastSector(int track) const {
    if (!drive_) {
        return (lsn_t)-1;
    }
    return cdio_cddap_track_lastsector(drive_, track);
}

int CDDrive::readSector(void* buffer, lsn_t lsn, int sectors) {
    if (!drive_) {
        return -1;
    }
    return cdio_cddap_read(drive_, static_cast<char*>(buffer), lsn, sectors);
}
std::string CDDrive::getDiscId() const {
    if (!drive_ || !cdio_ || track_count_ == 0) {
        return "";
    }
    
    // Calculate CDDB discid: 
    // offset0 = sum of all track offsets (mod 256)
    // offset1 = total_time in seconds (lead-out start / 75)
    // discid = (offset0 << 24) | (offset1 << 8) | num_tracks
    
    unsigned int offset0 = 0;
    unsigned int total_time = 0;
    
    // Sum all track offsets
    for (int track = 1; track <= track_count_; track++) {
        lsn_t first_sector = cdio_cddap_track_firstsector(drive_, track);
        offset0 += (first_sector / 75) % 256;
    }
    
    // Get lead-out (end of disc) position
    lsn_t lead_out = cdio_cddap_track_lastsector(drive_, track_count_);
    total_time = (lead_out / 75);
    
    // Calculate CDDB discid as hex string
    unsigned int discid = (offset0 << 24) | (total_time << 8) | track_count_;
    
    char buffer[16];
    snprintf(buffer, sizeof(buffer), "%08x", discid);
    
    // INFO_PRINT("Calculated discid: %s (offset0=%u, time=%u, tracks=%d)\n", 
    //            buffer, offset0, total_time, track_count_);
    
    return std::string(buffer);
}

std::vector<int> CDDrive::getTrackDurations() const {
    std::vector<int> durations;
    if (!drive_ || track_count_ <= 0) {
        return durations;
    }
    durations.reserve(track_count_);
    for (int track = 1; track <= track_count_; ++track) {
        lsn_t first = cdio_cddap_track_firstsector(drive_, track);
        lsn_t last = cdio_cddap_track_lastsector(drive_, track);
        if (first < 0 || last < first) {
            durations.push_back(0);
            continue;
        }
        // 75 sectors per second in CD-DA
        int seconds = static_cast<int>((last - first + 1) / 75);
        durations.push_back(seconds);
    }
    return durations;
}

MusicBrainzDiscInfo CDDrive::getMusicBrainzInfo() const {
    MusicBrainzDiscInfo info;
    
    if (!drive_ || !cdio_ || track_count_ == 0) {
        ERROR_PRINT("Cannot get MusicBrainz info: CD not open\n");
        return info;
    }
    
    // Récupération de la TOC selon la spec MusicBrainz
    // Les offsets doivent être en frames (sectors) avec +150 pour le lead-in
    
    int first_track = 1;
    int last_track = track_count_;
    std::vector<int> track_offsets;
    
    // Pour chaque piste, récupérer l'offset (LSN + 150)
    for (int track = 1; track <= track_count_; track++) {
        lsn_t lsn = cdio_get_track_lsn(cdio_, track);
        int offset = lsn + 150;  // Ajout du lead-in standard
        track_offsets.push_back(offset);
        DEBUG_PRINT("Track %d: LSN=%d, Offset=%d\n", track, (int)lsn, offset);
    }
    
    // Lead-out offset (fin du disque + 150)
    lsn_t leadout_lsn = cdio_get_track_lsn(cdio_, CDIO_CDROM_LEADOUT_TRACK);
    int leadout_offset = leadout_lsn + 150;
    DEBUG_PRINT("Lead-out: LSN=%d, Offset=%d\n", (int)leadout_lsn, leadout_offset);
    
    // Calcul du Disc ID MusicBrainz
    MusicBrainzClient mb_client;
    std::string disc_id = mb_client.calculateDiscId(first_track, last_track, 
                                                     track_offsets, leadout_offset);
    
    // INFO_PRINT("MusicBrainz Disc ID calculated: %s\n", disc_id.c_str());
    
    // Simple interrogation de l'API MusicBrainz (une seule tentative)
    info = mb_client.queryDiscInfo(disc_id);
    
    if (info.found) {
        // INFO_PRINT("=== MusicBrainz Info Retrieved ===\n");
        // INFO_PRINT("Artist: %s\n", info.artist.c_str());
        // INFO_PRINT("Album:  %s\n", info.album.c_str());
        // INFO_PRINT("Tracks: %zu\n", info.trackTitles.size());
        // for (size_t i = 0; i < info.trackTitles.size(); i++) {
        //     INFO_PRINT("  %2zu. %s\n", i + 1, info.trackTitles[i].c_str());
        // }
        // INFO_PRINT("==================================\n");
    } else {
        // INFO_PRINT("No MusicBrainz data found for Disc ID: %s\n", disc_id.c_str());
    }
    
    return info;
}