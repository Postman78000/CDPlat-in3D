#include "CDDrive.hpp"
#include "../core/platform.h"
#include "Debug.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <system_error>

#if CDP_CD_LIBCDIO
  #include <filesystem>
  #include <cdio/cdio.h>
  #if LIBCDIO_VERSION_NUM >= 90
    #include <cdio/paranoia/cdda.h>
    #include <cdio/paranoia/paranoia.h>
  #else
    #include <cdio/cdda.h>
    #include <cdio/paranoia.h>
  #endif
#elif CDP_CD_WIN32
  #include <windows.h>
  #include <winioctl.h>
  #include <ntddcdrm.h>
  #include <ntddstor.h>
#endif

namespace {
constexpr const char* kDefaultDeviceSentinel = "/dev/cdrom";

#if CDP_CD_WIN32
// "D", "D:", "D:\" ou "\\.\D:" -> L"\\.\D:" ; vide si non reconnu
std::wstring toWindowsDevice(const std::string& device) {
    std::string name = device;
    if (name.rfind("\\\\.\\", 0) == 0) {
        name = name.substr(4);
    }
    if (name.empty() || !std::isalpha(static_cast<unsigned char>(name[0]))) {
        return std::wstring();
    }
    if (name.size() > 3 || (name.size() >= 2 && name[1] != ':')) {
        return std::wstring();
    }
    std::wstring path = L"\\\\.\\";
    path.push_back(static_cast<wchar_t>(std::toupper(static_cast<unsigned char>(name[0]))));
    path.push_back(L':');
    return path;
}

HANDLE openDevice(const std::string& device, DWORD access) {
    const std::wstring path = toWindowsDevice(device);
    if (path.empty()) {
        return INVALID_HANDLE_VALUE;
    }
    return CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                       OPEN_EXISTING, 0, nullptr);
}

// Adresse TOC (Msf = FALSE) : LBA sur 4 octets, gros-boutiste
cdp_lsn_t tocAddress(const UCHAR address[4]) {
    return static_cast<cdp_lsn_t>((static_cast<uint32_t>(address[0]) << 24) |
                                  (static_cast<uint32_t>(address[1]) << 16) |
                                  (static_cast<uint32_t>(address[2]) << 8) |
                                  static_cast<uint32_t>(address[3]));
}
#endif
}

struct CDDrive::Impl {
#if CDP_CD_LIBCDIO
    CdIo_t* cdio{nullptr};
    cdrom_drive_t* drive{nullptr};
#elif CDP_CD_WIN32
    HANDLE handle{INVALID_HANDLE_VALUE};
#endif
};

CDDrive::CDDrive() : impl_(std::make_unique<Impl>()) {
}

CDDrive::~CDDrive() {
    close();
}

std::string CDDrive::resolveDevicePath(const char* requestedDevice) {
    if (requestedDevice && requestedDevice[0] != '\0' &&
        std::strcmp(requestedDevice, kDefaultDeviceSentinel) != 0) {
        return requestedDevice;
    }

#if CDP_CD_LIBCDIO
    for (const char* candidate : {"/dev/sr0", "/dev/sr1"}) {
        std::error_code ec;
        if (std::filesystem::exists(candidate, ec)) {
            return candidate;
        }
    }
    return "/dev/sr0";
#elif CDP_CD_WIN32
    const DWORD drives = GetLogicalDrives();
    for (int index = 0; index < 26; ++index) {
        if ((drives & (1u << index)) == 0) {
            continue;
        }
        const wchar_t root[] = {static_cast<wchar_t>(L'A' + index), L':', L'\\', L'\0'};
        if (GetDriveTypeW(root) == DRIVE_CDROM) {
            return std::string(1, static_cast<char>('A' + index)) + ":";
        }
    }
    return "D:";
#endif
}

bool CDDrive::isOpen() const {
#if CDP_CD_LIBCDIO
    return impl_->drive != nullptr;
#elif CDP_CD_WIN32
    return impl_->handle != INVALID_HANDLE_VALUE;
#endif
}

bool CDDrive::remoteSession() {
#if CDP_CD_WIN32
    return GetSystemMetrics(SM_REMOTESESSION) != 0;
#else
    return false;
#endif
}

bool CDDrive::open(const char* device) {
    close();
    access_denied_ = false;
    if (!device) {
        return false;
    }

#if CDP_CD_LIBCDIO
    char* msg = nullptr;

    impl_->cdio = cdio_open(device, DRIVER_UNKNOWN);
    if (!impl_->cdio) {
        ERROR_PRINT("Failed to open device %s\n", device);
        return false;
    }

    cdio_set_speed(impl_->cdio, 1);

    impl_->drive = cdio_cddap_identify_cdio(impl_->cdio, CDDA_MESSAGE_LOGIT, &msg);
    if (!impl_->drive) {
        ERROR_PRINT("Failed to identify drive\n");
        close();
        return false;
    }

    cdio_cddap_verbose_set(impl_->drive, CDDA_MESSAGE_LOGIT, CDDA_MESSAGE_LOGIT);
    impl_->drive->b_swap_bytes = 1;

    if (cdio_cddap_open(impl_->drive)) {
        ERROR_PRINT("Unable to open disc\n");
        close();
        return false;
    }

    const int trackCount = cdio_get_num_tracks(impl_->cdio);
    if (trackCount <= 0 || trackCount > CDIO_CD_MAX_TRACKS) {
        ERROR_PRINT("Invalid track count: %d\n", trackCount);
        close();
        return false;
    }

    for (int number = 1; number <= trackCount; ++number) {
        TocTrack track{};
        track.number = number;
        track.firstLsn = cdio_cddap_track_firstsector(impl_->drive, static_cast<track_t>(number));
        track.lastLsn = cdio_cddap_track_lastsector(impl_->drive, static_cast<track_t>(number));
        track.audio = cdio_cddap_track_audiop(impl_->drive, static_cast<track_t>(number)) == 1;
        toc_.tracks.push_back(track);
    }
    toc_.first = 1;
    toc_.last = trackCount;
    toc_.leadout = cdio_get_track_lsn(impl_->cdio, CDIO_CDROM_LEADOUT_TRACK);
    keepAudioTracks();
    return !toc_.tracks.empty();

#elif CDP_CD_WIN32
    impl_->handle = openDevice(device, GENERIC_READ);
    if (impl_->handle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        access_denied_ = error == ERROR_ACCESS_DENIED;
        ERROR_PRINT("Failed to open device %s (error %lu%s)\n", device, error,
                    error == ERROR_ACCESS_DENIED ? " : access denied to the raw drive" : "");
        return false;
    }

    CDROM_READ_TOC_EX request{};
    request.Format = CDROM_READ_TOC_EX_FORMAT_TOC;
    request.Msf = 0;
    request.SessionTrack = 1;

    CDROM_TOC raw{};
    DWORD returned = 0;
    if (!DeviceIoControl(impl_->handle, IOCTL_CDROM_READ_TOC_EX, &request, sizeof(request),
                         &raw, sizeof(raw), &returned, nullptr)) {
        ERROR_PRINT("Unable to read disc TOC (error %lu)\n", GetLastError());
        close();
        return false;
    }

    const int first = raw.FirstTrack;
    const int count = raw.LastTrack - raw.FirstTrack + 1;
    // TrackData[count] est l'entrée du lead-out
    if (first < 1 || count <= 0 || count >= MAXIMUM_NUMBER_TRACKS) {
        ERROR_PRINT("Invalid TOC (tracks %d..%d)\n", raw.FirstTrack, raw.LastTrack);
        close();
        return false;
    }

    bool hasAudio = false;
    for (int i = 0; i < count; ++i) {
        TocTrack track{};
        track.number = first + i;
        track.firstLsn = tocAddress(raw.TrackData[i].Address);
        track.lastLsn = tocAddress(raw.TrackData[i + 1].Address) - 1;
        track.audio = (raw.TrackData[i].Control & 0x4) == 0;
        hasAudio = hasAudio || track.audio;
        toc_.tracks.push_back(track);
    }
    if (!hasAudio) {
        ERROR_PRINT("No audio track on disc\n");
        close();
        return false;
    }
    toc_.first = first;
    toc_.last = first + count - 1;
    toc_.leadout = tocAddress(raw.TrackData[count].Address);
    keepAudioTracks();
    return !toc_.tracks.empty();
#endif
}

void CDDrive::close() {
#if CDP_CD_LIBCDIO
    if (impl_->drive) {
        cdio_cddap_close_no_free_cdio(impl_->drive);
        impl_->drive = nullptr;
    }
    if (impl_->cdio) {
        cdio_destroy(impl_->cdio);
        impl_->cdio = nullptr;
    }
#elif CDP_CD_WIN32
    if (impl_->handle != INVALID_HANDLE_VALUE) {
        CloseHandle(impl_->handle);
        impl_->handle = INVALID_HANDLE_VALUE;
    }
#endif
    toc_ = Toc{};
    disc_ = Toc{};
}

void CDDrive::eject() {
#if CDP_CD_LIBCDIO
    if (impl_->cdio) {
        cdio_eject_media(&impl_->cdio);
    }
#elif CDP_CD_WIN32
    if (impl_->handle == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD returned = 0;
    PREVENT_MEDIA_REMOVAL allow{};
    allow.PreventMediaRemoval = FALSE;
    DeviceIoControl(impl_->handle, IOCTL_STORAGE_MEDIA_REMOVAL, &allow, sizeof(allow),
                    nullptr, 0, &returned, nullptr);
    if (!DeviceIoControl(impl_->handle, IOCTL_STORAGE_EJECT_MEDIA, nullptr, 0,
                         nullptr, 0, &returned, nullptr)) {
        ERROR_PRINT("Eject failed (error %lu)\n", GetLastError());
    }
#endif
}

bool CDDrive::hasMedia(const char* device) const {
    if (!device) {
        return false;
    }
#if CDP_CD_LIBCDIO
    // Ouverture temporaire pour interroger le type de disque
    CdIo_t* probe = cdio_open(device, DRIVER_UNKNOWN);
    if (!probe) {
        return false;
    }
    const discmode_t mode = cdio_get_discmode(probe);
    cdio_destroy(probe);
    return mode == CDIO_DISC_MODE_CD_DA ||
           mode == CDIO_DISC_MODE_CD_DATA ||
           mode == CDIO_DISC_MODE_CD_MIXED;
#elif CDP_CD_WIN32
    const HANDLE probe = openDevice(device, FILE_READ_ATTRIBUTES);
    if (probe == INVALID_HANDLE_VALUE) {
        return false;
    }
    DWORD returned = 0;
    const BOOL present = DeviceIoControl(probe, IOCTL_STORAGE_CHECK_VERIFY2, nullptr, 0,
                                         nullptr, 0, &returned, nullptr);
    CloseHandle(probe);
    return present != FALSE;
#endif
}

void CDDrive::keepAudioTracks() {
    disc_ = toc_;
    toc_.tracks = cd_toc::audioTracks(disc_);
    toc_.first = 1;
    toc_.last = static_cast<int>(toc_.tracks.size());
}

const TocTrack* CDDrive::findTrack(int track) const {
    for (const TocTrack& entry : toc_.tracks) {
        if (entry.number == track) {
            return &entry;
        }
    }
    return nullptr;
}

cdp_lsn_t CDDrive::getTrackFirstSector(int track) const {
    const TocTrack* entry = findTrack(track);
    return entry ? entry->firstLsn : -1;
}

cdp_lsn_t CDDrive::getTrackLastSector(int track) const {
    const TocTrack* entry = findTrack(track);
    return entry ? entry->lastLsn : -1;
}

int CDDrive::readSector(void* buffer, cdp_lsn_t lsn, int sectors) {
    if (!isOpen() || !buffer || sectors <= 0) {
        return -1;
    }
#if CDP_CD_LIBCDIO
    return static_cast<int>(cdio_cddap_read(impl_->drive, buffer, lsn, sectors));
#elif CDP_CD_WIN32
    constexpr int kMaxSectorsPerRead = 20;
    constexpr int kAttempts = 3;
    unsigned char* out = static_cast<unsigned char*>(buffer);
    int done = 0;
    while (done < sectors) {
        const int chunk = (std::min)(sectors - done, kMaxSectorsPerRead);
        RAW_READ_INFO info{};
        info.DiskOffset.QuadPart = static_cast<LONGLONG>(lsn + done) * 2048;
        info.SectorCount = static_cast<ULONG>(chunk);
        info.TrackMode = CDDA;

        bool ok = false;
        for (int attempt = 0; attempt < kAttempts && !ok; ++attempt) {
            DWORD returned = 0;
            ok = DeviceIoControl(impl_->handle, IOCTL_CDROM_RAW_READ, &info, sizeof(info),
                                 out + static_cast<size_t>(done) * kCdSectorBytes,
                                 static_cast<DWORD>(chunk) * kCdSectorBytes,
                                 &returned, nullptr) &&
                 returned == static_cast<DWORD>(chunk) * kCdSectorBytes;
        }
        if (!ok) {
            return done > 0 ? done : -1;
        }
        done += chunk;
    }
    return done;
#endif
}

std::string CDDrive::getDiscId() const {
    return isOpen() ? cd_toc::cddbDiscId(disc_) : std::string();
}

std::vector<int> CDDrive::getTrackDurations() const {
    return cd_toc::trackDurations(toc_);
}

MusicBrainzToc CDDrive::getMusicBrainzToc() const {
    return cd_toc::musicBrainzToc(disc_);
}
