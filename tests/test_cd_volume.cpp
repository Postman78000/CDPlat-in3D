// Volume du lecteur de CD : le gain est appliqué à une copie des échantillons, juste
// avant la sortie ; à 100 les échantillons passent inchangés, et le spectre reste
// avant gain. Le lecteur de CD et la sortie audio sont simulés : chaque secteur porte
// un niveau constant.
#include "test_check.h"

#include "../src/AudioPlayer.hpp"
#include "../core/spectrum_lcd_adapter.h"
#include "../core/volume_law.h"

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace {

constexpr int16_t kLevel = 10000;

struct Heard {
    int16_t first{0};
    int16_t last{0};
    bool uniform{true};      // tous les échantillons d'un secteur sont égaux (hors rampe)
};

std::mutex heardMutex;
std::vector<Heard> heard;
std::vector<int16_t> analysed;

size_t count() {
    std::lock_guard<std::mutex> lock(heardMutex);
    return heard.size();
}

// Attend « n » écritures de plus, puis rend les dernières
std::vector<Heard> listen(size_t n) {
    const size_t target = count() + n;
    for (int i = 0; i < 3000 && count() < target; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(count() >= target);
    std::lock_guard<std::mutex> lock(heardMutex);
    return std::vector<Heard>(heard.end() - static_cast<std::ptrdiff_t>(n), heard.end());
}

} // namespace

struct CDDrive::Impl {};
CDDrive::CDDrive() : toc_() { toc_.tracks.resize(2); }
CDDrive::~CDDrive() = default;
cdp_lsn_t CDDrive::getTrackFirstSector(int track) const { return track == 1 ? 0 : 100000; }
cdp_lsn_t CDDrive::getTrackLastSector(int track) const {
    return track == 1 ? 99999 : 199999;
}
int CDDrive::readSector(void* buffer, cdp_lsn_t, int sectors) {
    int16_t* data = static_cast<int16_t*>(buffer);
    for (size_t i = 0; i < static_cast<size_t>(sectors) * kCdSectorBytes / 2; ++i) {
        data[i] = kLevel;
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
    Heard h;
    h.first = frames[0];
    h.last = frames[frameCount * 2 - 1];
    {
        std::lock_guard<std::mutex> lock(heardMutex);
        heard.push_back(h);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
    return static_cast<long>(frameCount);
}
bool AudioOutput::recover(long) { return false; }
std::string AudioOutput::lastError() const { return std::string(); }

void SpectrumLCDAdapter::push_audio_samples(const int16_t* samples, size_t) {
    std::lock_guard<std::mutex> lock(heardMutex);
    analysed.push_back(samples[0]);
}

int main() {
    // La loi : 100 donne exactement 1, 0 et muet le silence, entre les deux décroissante
    CHECK(cdp::volumeGain(100, false) == 1.0f);
    CHECK(cdp::volumeGain(0, false) == 0.0f && cdp::volumeGain(80, true) == 0.0f);
    CHECK(cdp::volumeGain(50, false) < cdp::volumeGain(51, false));

    CDDrive drive;
    AudioOutput output;
    AudioPlayer player(drive, output);
    // Analyseur simulé : seul push_audio_samples est appelé, il n'utilise aucun membre
    alignas(SpectrumLCDAdapter) static unsigned char spectrum[sizeof(SpectrumLCDAdapter)];
    player.setSpectrumAdapter(reinterpret_cast<SpectrumLCDAdapter*>(spectrum));
    CHECK(player.volume() == 100 && !player.muted());
    CHECK(player.play(1));

    // 100, sans muet : passage direct, bit à bit
    for (const Heard& h : listen(20)) {
        CHECK(h.first == kLevel && h.last == kLevel);
    }

    // 50 : après la rampe, le niveau de la loi ; le spectre reste avant gain
    player.setVolume(50);
    listen(4);
    const int expected = static_cast<int>(kLevel * cdp::volumeGain(50, false));
    for (const Heard& h : listen(10)) {
        CHECK(std::abs(h.first - expected) <= 1 && std::abs(h.last - expected) <= 1);
    }
    {
        std::lock_guard<std::mutex> lock(heardMutex);
        CHECK(!analysed.empty());
        for (const int16_t sample : analysed) {
            CHECK(sample == kLevel);
        }
    }

    // La rampe : le secteur du changement va de l'ancien niveau au nouveau, sans saut
    player.setVolume(100);
    {
        const std::vector<Heard> ramp = listen(6);
        bool settled = false;
        for (const Heard& h : ramp) {
            settled = settled || h.last == kLevel;
            CHECK(h.first >= expected - 1 && h.first <= kLevel);
        }
        CHECK(settled);
    }
    for (const Heard& h : listen(10)) {
        CHECK(h.first == kLevel && h.last == kLevel);   // de nouveau bit à bit
    }

    // Muet : silence, volume conservé ; fin du muet : le niveau revient
    player.setMuted(true);
    listen(4);
    for (const Heard& h : listen(5)) {
        CHECK(h.first == 0 && h.last == 0);
    }
    CHECK(player.volume() == 100 && player.muted());
    player.setMuted(false);
    listen(4);
    for (const Heard& h : listen(5)) {
        CHECK(h.first == kLevel && h.last == kLevel);
    }

    // Volume 0 : silence ; valeurs hors limites ramenées dans 0..100
    player.setVolume(-20);
    CHECK(player.volume() == 0);
    listen(4);
    for (const Heard& h : listen(5)) {
        CHECK(h.first == 0);
    }
    player.setVolume(500);
    CHECK(player.volume() == 100);

    player.stop();
    return TEST_RESULT();
}
