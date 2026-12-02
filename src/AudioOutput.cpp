#include "AudioOutput.hpp"
#include "../core/pcm_output.h"
#include "../core/platform.h"
#include "Debug.hpp"

#include <utility>

#if CDP_AUDIO_ALSA
  #include <alsa/asoundlib.h>
  #include <algorithm>
  #include <cctype>
  #include <cerrno>
  #include <cstdio>
  #include <cstdlib>
  #include <unistd.h>
  #include <vector>
#elif CDP_AUDIO_MINIAUDIO
  #define MINIAUDIO_IMPLEMENTATION
  #define MA_NO_DECODING
  #define MA_NO_ENCODING
  #define MA_NO_GENERATION
  #define MA_NO_ENGINE
  #define MA_NO_NODE_GRAPH
  #define MA_NO_RESOURCE_MANAGER
  #ifdef _MSC_VER
    #pragma warning(push, 0)
  #endif
  #include <miniaudio.h>
  #ifdef _MSC_VER
    #pragma warning(pop)
  #endif
  #include <algorithm>
  #include <chrono>
  #include <condition_variable>
  #include <cstring>
  #include <mutex>
  #include <vector>
#endif

// ============================================================================
// Partie commune
// ============================================================================
bool AudioOutput::setDevice(const std::string& deviceName) {
    if (deviceName.empty()) {
        return false;
    }

    if (device_name_ == deviceName && isInitialized()) {
        return true;
    }

    close();
    device_name_ = deviceName;
    return initialize();
}

#if CDP_AUDIO_ALSA
// ============================================================================
// ALSA (Linux)
// ============================================================================
namespace {
std::string toLower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

bool containsAnyKeyword(const std::string& haystack, const std::vector<std::string>& keywords) {
    for (const auto& keyword : keywords) {
        if (!keyword.empty() && haystack.find(keyword) != std::string::npos) {
            return true;
        }
    }
    return false;
}

int firstPlaybackPcmDeviceForCard(int card) {
    std::string ctlName = "hw:" + std::to_string(card);
    snd_ctl_t* ctl = nullptr;
    if (snd_ctl_open(&ctl, ctlName.c_str(), 0) < 0 || !ctl) {
        return 0;
    }

    int device = -1;
    int foundDevice = -1;
    while (snd_ctl_pcm_next_device(ctl, &device) >= 0 && device >= 0) {
        snd_pcm_info_t* pcmInfo = nullptr;
        snd_pcm_info_alloca(&pcmInfo);
        snd_pcm_info_set_device(pcmInfo, static_cast<unsigned int>(device));
        snd_pcm_info_set_subdevice(pcmInfo, 0);
        snd_pcm_info_set_stream(pcmInfo, SND_PCM_STREAM_PLAYBACK);
        if (snd_ctl_pcm_info(ctl, pcmInfo) >= 0) {
            foundDevice = device;
            break;
        }
    }

    snd_ctl_close(ctl);
    return foundDevice >= 0 ? foundDevice : 0;
}

std::string buildPlughwSpec(int card) {
    const int device = firstPlaybackPcmDeviceForCard(card);
    return "plughw:" + std::to_string(card) + "," + std::to_string(device);
}

} // namespace

std::string cdp::detectUsbPlaybackDevice() {
    std::string preferredMatch;
    std::string usbFallback;

    const std::vector<std::string> preferredKeywords = {
        "jcally", "jm6", "cx31993", "max97220", "hifiaudio"
    };
    const std::vector<std::string> usbKeywords = {
        "usb", "dongle", "dac", "uac"
    };

    int card = -1;
    if (snd_card_next(&card) < 0) {
        return std::string();
    }

    while (card >= 0) {
        char* cardName = nullptr;
        char* cardLongName = nullptr;
        std::string lowered;

        if (snd_card_get_name(card, &cardName) >= 0 && cardName) {
            lowered += toLower(cardName);
            std::free(cardName);
        }
        if (snd_card_get_longname(card, &cardLongName) >= 0 && cardLongName) {
            if (!lowered.empty()) {
                lowered += " ";
            }
            lowered += toLower(cardLongName);
            std::free(cardLongName);
        }

        if (!lowered.empty()) {
            if (containsAnyKeyword(lowered, preferredKeywords)) {
                preferredMatch = buildPlughwSpec(card);
                break;
            }
            if (usbFallback.empty() && containsAnyKeyword(lowered, usbKeywords)) {
                usbFallback = buildPlughwSpec(card);
            }
        }

        if (snd_card_next(&card) < 0) {
            break;
        }
    }

    if (!preferredMatch.empty()) {
        return preferredMatch;
    }

    return usbFallback;
}

struct AudioOutput::Impl {
    snd_pcm_t* pcm{nullptr};
    std::string lastError;
};

AudioOutput::AudioOutput(std::string deviceName)
    : impl_(std::make_unique<Impl>()), device_name_(std::move(deviceName)) {
}

AudioOutput::~AudioOutput() {
    close();
}

bool AudioOutput::isInitialized() const {
    return impl_->pcm != nullptr;
}

std::string AudioOutput::lastError() const {
    return impl_->lastError;
}

bool AudioOutput::initialize() {
    close();
    int err = 0;
    snd_pcm_hw_params_t* hw_params;
    snd_pcm_sw_params_t* sw_params;

    std::vector<std::string> openCandidates;
    if (device_name_ == "default") {
        const std::string usbDevice = cdp::detectUsbPlaybackDevice();
        if (!usbDevice.empty()) {
            openCandidates.push_back(usbDevice);
        }
        openCandidates.push_back("default");
    } else {
        openCandidates.push_back(device_name_);
    }

    std::string selectedDevice;
    for (const std::string& candidate : openCandidates) {
        err = snd_pcm_open(&impl_->pcm, candidate.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
        if (err >= 0) {
            selectedDevice = candidate;
            break;
        }
        ERROR_PRINT("ALSA: cannot open audio device '%s': %s\n", candidate.c_str(), snd_strerror(err));
    }

    if (!impl_->pcm) {
        impl_->lastError = snd_strerror(err);
        return false;
    }
    device_name_ = selectedDevice;
    DEBUG_PRINT("ALSA: using audio device '%s'\n", device_name_.c_str());
    
    err = snd_pcm_hw_params_malloc(&hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot allocate hardware parameter structure: %s\n", snd_strerror(err));
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_any(impl_->pcm, hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot initialize hardware parameter structure: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_access(impl_->pcm, hw_params, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set access type: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_format(impl_->pcm, hw_params, SND_PCM_FORMAT_S16_LE);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set sample format: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    unsigned int rate = SAMPLE_RATE;
    err = snd_pcm_hw_params_set_rate_near(impl_->pcm, hw_params, &rate, 0);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set sample rate: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_channels(impl_->pcm, hw_params, CHANNELS);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set channel count: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }

    unsigned int bufferTimeUs = 200000; // 200 ms
    unsigned int periodTimeUs = 50000;  // 50 ms
    snd_pcm_hw_params_set_buffer_time_near(impl_->pcm, hw_params, &bufferTimeUs, nullptr);
    snd_pcm_hw_params_set_period_time_near(impl_->pcm, hw_params, &periodTimeUs, nullptr);
    
    err = snd_pcm_hw_params(impl_->pcm, hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set parameters: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    snd_pcm_uframes_t bufferSize = 0;
    snd_pcm_uframes_t periodSize = 0;
    snd_pcm_hw_params_get_buffer_size(hw_params, &bufferSize);
    snd_pcm_hw_params_get_period_size(hw_params, &periodSize, nullptr);

    snd_pcm_hw_params_free(hw_params);

    err = snd_pcm_sw_params_malloc(&sw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot allocate software parameter structure: %s\n", snd_strerror(err));
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }

    err = snd_pcm_sw_params_current(impl_->pcm, sw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot get current software parameters: %s\n", snd_strerror(err));
        snd_pcm_sw_params_free(sw_params);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }

    if (periodSize > 0) {
        snd_pcm_sw_params_set_avail_min(impl_->pcm, sw_params, periodSize);
    }
    if (bufferSize > periodSize && periodSize > 0) {
        snd_pcm_sw_params_set_start_threshold(impl_->pcm, sw_params, bufferSize - periodSize);
    }

    err = snd_pcm_sw_params(impl_->pcm, sw_params);
    snd_pcm_sw_params_free(sw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set software parameters: %s\n", snd_strerror(err));
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    err = snd_pcm_prepare(impl_->pcm);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot prepare audio interface for use: %s\n", snd_strerror(err));
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        return false;
    }
    
    // fprintf(stderr, "ALSA: audio device initialized (44100 Hz, 16-bit, stereo)\n");
    return true;
}

bool AudioOutput::prepare() {
    if (!impl_->pcm) {
        return false;
    }

    const int err = snd_pcm_prepare(impl_->pcm);
    if (err < 0) {
        impl_->lastError = snd_strerror(err);
        ERROR_PRINT("ALSA: cannot prepare audio interface: %s\n", snd_strerror(err));
        return false;
    }

    return true;
}

void AudioOutput::stop() {
    if (impl_->pcm) {
        snd_pcm_drop(impl_->pcm);
        DEBUG_PRINT("ALSA: audio stopped\n");
    }
}

void AudioOutput::close() {
    if (impl_->pcm) {
        snd_pcm_drop(impl_->pcm);
        snd_pcm_close(impl_->pcm);
        impl_->pcm = nullptr;
        DEBUG_PRINT("ALSA: audio device closed\n");
    }
}

long AudioOutput::write(const int16_t* frames, size_t frameCount) {
    if (!impl_->pcm) {
        return -1;
    }
    const snd_pcm_sframes_t written = snd_pcm_writei(impl_->pcm, frames, frameCount);
    if (written < 0) {
        impl_->lastError = snd_strerror(static_cast<int>(written));
    }
    return static_cast<long>(written);
}

bool AudioOutput::recover(long error) {
    if (!impl_->pcm) {
        return false;
    }

    int result = static_cast<int>(error);
    if (error == -EPIPE) {
        result = snd_pcm_prepare(impl_->pcm);
    } else if (error == -ESTRPIPE) {
        while ((result = snd_pcm_resume(impl_->pcm)) == -EAGAIN) {
            usleep(1000);
        }
        if (result < 0) {
            result = snd_pcm_prepare(impl_->pcm);
        }
    }

    if (result < 0) {
        impl_->lastError = snd_strerror(result);
        return false;
    }
    return true;
}

#elif CDP_AUDIO_MINIAUDIO
// ============================================================================
// miniaudio (WASAPI sous Windows) : anneau de 200 ms alimenté par write()
// ============================================================================
struct AudioOutput::Impl {
    static constexpr size_t kRingFrames = SAMPLE_RATE / 5;

    ma_device device{};
    bool initialized{false};
    std::string lastError;

    std::mutex mutex;
    std::condition_variable spaceAvailable;
    std::vector<int16_t> ring = std::vector<int16_t>(kRingFrames * CHANNELS);
    size_t readIndex{0};   // en trames
    size_t queued{0};      // en trames
    bool accepting{false};

    static void callback(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
        Impl* self = static_cast<Impl*>(device->pUserData);
        int16_t* out = static_cast<int16_t*>(output);
        std::unique_lock<std::mutex> lock(self->mutex);
        const size_t frames = (std::min)(static_cast<size_t>(frameCount), self->queued);
        size_t copied = 0;
        while (copied < frames) {
            const size_t chunk = (std::min)(frames - copied, kRingFrames - self->readIndex);
            std::memcpy(out + copied * CHANNELS, self->ring.data() + self->readIndex * CHANNELS,
                        chunk * CHANNELS * sizeof(int16_t));
            self->readIndex = (self->readIndex + chunk) % kRingFrames;
            copied += chunk;
        }
        self->queued -= frames;
        lock.unlock();
        // Le reste du tampon est déjà mis à zéro par miniaudio
        self->spaceAvailable.notify_one();
    }
};

AudioOutput::AudioOutput(std::string deviceName)
    : impl_(std::make_unique<Impl>()), device_name_(std::move(deviceName)) {
}

AudioOutput::~AudioOutput() {
    close();
}

bool AudioOutput::isInitialized() const {
    return impl_->initialized;
}

std::string AudioOutput::lastError() const {
    return impl_->lastError;
}

bool AudioOutput::initialize() {
    close();

    ma_device_config config = ma_device_config_init(ma_device_type_playback);
    config.playback.format = ma_format_s16;
    config.playback.channels = CHANNELS;
    config.sampleRate = SAMPLE_RATE;
    config.dataCallback = &Impl::callback;
    config.pUserData = impl_.get();

    // Seul le périphérique par défaut est géré par ce backend
    ma_result result = ma_device_init(nullptr, &config, &impl_->device);
    if (result == MA_SUCCESS) {
        result = ma_device_start(&impl_->device);
        if (result != MA_SUCCESS) {
            ma_device_uninit(&impl_->device);
        }
    }
    if (result != MA_SUCCESS) {
        impl_->lastError = ma_result_description(result);
        ERROR_PRINT("Audio: cannot open default device: %s\n", impl_->lastError.c_str());
        return false;
    }

    device_name_ = "default";
    impl_->initialized = true;
    prepare();
    return true;
}

bool AudioOutput::prepare() {
    if (!impl_->initialized) {
        return false;
    }
    // Les échantillons déjà en file sont conservés (enchaînement des pistes)
    std::lock_guard<std::mutex> lock(impl_->mutex);
    impl_->accepting = true;
    return true;
}

void AudioOutput::stop() {
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->accepting = false;
        impl_->queued = 0;
        impl_->readIndex = 0;
    }
    impl_->spaceAvailable.notify_all();
}

void AudioOutput::close() {
    if (!impl_->initialized) {
        return;
    }
    stop();
    ma_device_uninit(&impl_->device);
    impl_->initialized = false;
}

long AudioOutput::write(const int16_t* frames, size_t frameCount) {
    if (!impl_->initialized) {
        return -1;
    }
    size_t done = 0;
    std::unique_lock<std::mutex> lock(impl_->mutex);
    while (done < frameCount) {
        const bool ready = impl_->spaceAvailable.wait_for(lock, std::chrono::seconds(2), [this] {
            return !impl_->accepting || impl_->queued < Impl::kRingFrames;
        });
        if (!ready) {
            impl_->lastError = "audio device stalled";
            return -1;
        }
        if (!impl_->accepting) {
            impl_->lastError = "audio output stopped";
            return -1;
        }
        const size_t writeIndex = (impl_->readIndex + impl_->queued) % Impl::kRingFrames;
        const size_t chunk = (std::min)({frameCount - done, Impl::kRingFrames - impl_->queued,
                                         Impl::kRingFrames - writeIndex});
        std::memcpy(impl_->ring.data() + writeIndex * CHANNELS, frames + done * CHANNELS,
                    chunk * CHANNELS * sizeof(int16_t));
        impl_->queued += chunk;
        done += chunk;
    }
    return static_cast<long>(done);
}

bool AudioOutput::recover(long /*error*/) {
    return false;
}

#endif
