#ifndef CD_DRIVE_HPP
#define CD_DRIVE_HPP

#include <cdio/cdio.h>
#include <string>
#include <vector>
#if LIBCDIO_VERSION_NUM >= 90
#include <cdio/paranoia/cdda.h>
#include <cdio/paranoia/paranoia.h>
#else
#include <cdio/cdda.h>
#include <cdio/paranoia.h>
#endif

// Forward declaration
struct MusicBrainzDiscInfo;

class CDDrive {
public:
    CDDrive();
    ~CDDrive();

    bool open(const char* device);
    void close();
    void eject();
    int getTrackCount() const { return track_count_; }
    bool isOpen() const { return drive_ != nullptr; }
    CdIo_t* getCdio() const { return cdio_; }  // Get cdio handle for media detection
    bool hasMedia(const char* device) const;   // Check if media is present without opening
    
    lsn_t getTrackFirstSector(int track) const;
    lsn_t getTrackLastSector(int track) const;
    int readSector(void* buffer, lsn_t lsn, int sectors);
    
    // CDDB discid calculation - identifies CD for metadata lookup
    std::string getDiscId() const;
    std::vector<int> getTrackDurations() const; // Duration per track in seconds
    
    // MusicBrainz Disc ID and metadata retrieval
    MusicBrainzDiscInfo getMusicBrainzInfo() const;

private:
    CdIo_t* cdio_;
    cdrom_drive_t* drive_;
    int track_count_;
};

#endif // CD_DRIVE_HPP
