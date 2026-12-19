#ifndef CD_DRIVE_HPP
#define CD_DRIVE_HPP

#include "CDToc.hpp"

#include <memory>
#include <string>
#include <vector>

// Lecteur de CD audio. Backend choisi à la compilation :
// CDP_CD_LIBCDIO (Linux) ou CDP_CD_WIN32 (IOCTL Windows).
class CDDrive {
public:
    CDDrive();
    ~CDDrive();
    CDDrive(const CDDrive&) = delete;
    CDDrive& operator=(const CDDrive&) = delete;

    // Périphérique à utiliser : "requested", sauf s'il est vide ou vaut la
    // valeur par défaut "/dev/cdrom" (alors détection automatique)
    static std::string resolveDevicePath(const char* requested);

    bool open(const char* device);
    void close();
    void eject();
    int getTrackCount() const { return static_cast<int>(toc_.tracks.size()); }
    bool isOpen() const;
    // Le dernier open() a été refusé par le système (droits d'accès)
    bool accessDenied() const { return access_denied_; }
    // Session Bureau à distance : Windows y refuse par défaut l'accès au lecteur
    static bool remoteSession();
    bool hasMedia(const char* device) const;   // sans ouvrir le disque

    cdp_lsn_t getTrackFirstSector(int track) const;   // -1 si invalide
    cdp_lsn_t getTrackLastSector(int track) const;    // -1 si invalide

    // Lit `sectors` secteurs CD-DA (S16LE stéréo, 2352 octets chacun).
    // Retourne le nombre de secteurs lus ou -1.
    int readSector(void* buffer, cdp_lsn_t lsn, int sectors);

    std::string getDiscId() const;                // identifiant de type CDDB
    std::vector<int> getTrackDurations() const;   // secondes
    MusicBrainzToc getMusicBrainzToc() const;

private:
    struct Impl;
    const TocTrack* findTrack(int track) const;
    void keepAudioTracks();                       // à la fin de open()

    std::unique_ptr<Impl> impl_;
    Toc toc_;                                     // pistes audio seules : ce qui se lit
    Toc disc_;                                    // table complète : identifiants du disque
    bool access_denied_{false};
};

#endif // CD_DRIVE_HPP
