// AudioPlayer : la piste entendue est toujours la piste annoncée. Le lecteur de
// CD et la sortie audio sont simulés : chaque secteur porte son numéro, que la
// sortie relève.
#include "test_check.h"

#include "../src/AudioPlayer.hpp"
#include "../core/spectrum_lcd_adapter.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr int kTracks = 4;
constexpr cdp_lsn_t kTrackSectors = 3000;
constexpr cdp_lsn_t kFirstLsn = 1000;

cdp_lsn_t trackStart(int track) { return kFirstLsn + (track - 1) * kTrackSectors; }

std::mutex heardMutex;
std::vector<cdp_lsn_t> heard;

size_t heardCount() {
    std::lock_guard<std::mutex> lock(heardMutex);
    return heard.size();
}

// Attend que « count » secteurs de plus aient été joués
void listen(size_t count) {
    const size_t target = heardCount() + count;
    for (int i = 0; i < 2000 && heardCount() < target; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(heardCount() >= target);
}

void forget() {
    std::lock_guard<std::mutex> lock(heardMutex);
    heard.clear();
}

cdp_lsn_t firstHeard() {
    std::lock_guard<std::mutex> lock(heardMutex);
    return heard.empty() ? -1 : heard.front();
}

cdp_lsn_t lastHeard() {
    std::lock_guard<std::mutex> lock(heardMutex);
    return heard.empty() ? -1 : heard.back();
}

} // namespace

// ------------------------------------------------------------- simulations
struct CDDrive::Impl {};
CDDrive::CDDrive() : toc_() {
    toc_.tracks.resize(kTracks);
}
CDDrive::~CDDrive() = default;
cdp_lsn_t CDDrive::getTrackFirstSector(int track) const {
    return track >= 1 && track <= kTracks ? trackStart(track) : -1;
}
cdp_lsn_t CDDrive::getTrackLastSector(int track) const {
    return track >= 1 && track <= kTracks ? trackStart(track) + kTrackSectors - 1 : -1;
}
int CDDrive::readSector(void* buffer, cdp_lsn_t lsn, int sectors) {
    unsigned char* data = static_cast<unsigned char*>(buffer);
    for (int i = 0; i < sectors; ++i) {
        const cdp_lsn_t number = lsn + i;
        std::memset(data + i * kCdSectorBytes, 0, kCdSectorBytes);
        std::memcpy(data + i * kCdSectorBytes, &number, sizeof(number));
    }
    return sectors;
}

struct AudioOutput::Impl {};
AudioOutput::AudioOutput(std::string deviceName) : device_name_(std::move(deviceName)) {}
AudioOutput::~AudioOutput() = default;
bool AudioOutput::initialize() { return true; }
bool AudioOutput::prepare() { return true; }
void AudioOutput::stop() {}
bool AudioOutput::isInitialized() const { return true; }
long AudioOutput::write(const int16_t* frames, size_t frameCount) {
    cdp_lsn_t number = 0;
    std::memcpy(&number, frames, sizeof(number));
    {
        std::lock_guard<std::mutex> lock(heardMutex);
        heard.push_back(number);
    }
    // Plus rapide que le temps réel, mais assez lent pour ne pas finir la piste
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return static_cast<long>(frameCount);
}
bool AudioOutput::recover(long) { return false; }
std::string AudioOutput::lastError() const { return std::string(); }

void SpectrumLCDAdapter::push_audio_samples(const int16_t*, size_t) {}

// ------------------------------------------------------------------- essais
int main() {
    CDDrive drive;
    AudioOutput output;
    AudioPlayer player(drive, output);
    std::vector<int> finished;
    std::mutex finishedMutex;
    player.setTrackEndCallback([&](int track) {
        std::lock_guard<std::mutex> lock(finishedMutex);
        finished.push_back(track);
    });

    // Pause puis reprise, sans changer de piste : au même endroit
    CHECK(player.play(1));
    listen(100);
    player.pause();
    const cdp_lsn_t stopped = lastHeard();
    forget();
    player.resume();
    listen(10);
    CHECK(firstHeard() >= stopped - 1 && firstHeard() <= stopped + 1);

    // Pause, piste suivante, reprise : début de la piste 2
    player.pause();
    CHECK(player.nextTrack());
    CHECK(player.isPaused() && !player.isPlaying());
    CHECK(player.getCurrentTrack() == 2);
    CHECK(player.getCurrentTime() == 0);
    forget();
    player.resume();
    listen(10);
    std::printf("suivante en pause : secteur %d, attendu %d\n", static_cast<int>(firstHeard()),
                static_cast<int>(trackStart(2)));
    CHECK(firstHeard() == trackStart(2));
    CHECK(player.getCurrentTrack() == 2);

    // Pause, piste précédente, reprise : début de la piste 1
    listen(200);
    player.pause();
    CHECK(player.previousTrack());
    CHECK(player.isPaused());
    CHECK(player.getCurrentTime() == 0);
    forget();
    player.resume();
    listen(10);
    std::printf("precedente en pause : secteur %d, attendu %d\n", static_cast<int>(firstHeard()),
                static_cast<int>(trackStart(1)));
    CHECK(firstHeard() == trackStart(1));
    CHECK(player.getCurrentTrack() == 1);
    {
        std::lock_guard<std::mutex> lock(finishedMutex);
        CHECK(finished.empty());   // aucune fin de piste fictive
    }

    // Plusieurs changements pendant la même pause, avec passage d'un bout à l'autre
    player.pause();
    CHECK(player.previousTrack());   // 4
    CHECK(player.previousTrack());   // 3
    forget();
    player.resume();
    listen(10);
    CHECK(firstHeard() == trackStart(3));

    // En lecture : la nouvelle piste part de son début
    forget();
    CHECK(player.nextTrack());
    CHECK(player.isPlaying());
    listen(60);
    {
        std::lock_guard<std::mutex> lock(heardMutex);
        bool started = false;
        for (const cdp_lsn_t lsn : heard) {
            started = started || lsn == trackStart(4);
        }
        CHECK(started);
    }

    // À l'arrêt : la piste choisie est celle que la lecture lancera
    player.stop();
    CHECK(player.getCurrentTrack() == 1);
    CHECK(player.nextTrack());
    CHECK(!player.isPlaying() && !player.isPaused());
    forget();
    CHECK(player.play(player.getCurrentTrack()));
    listen(10);
    CHECK(firstHeard() == trackStart(2));
    player.stop();

    return TEST_RESULT();
}
