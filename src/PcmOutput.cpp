// Sortie PCM flottante au taux natif : ALSA (Linux) ou miniaudio (Windows).
// L'implémentation de miniaudio est compilée dans AudioOutput.cpp
#include "core/pcm_output.h"

#include "../core/platform.h"
#include "Debug.hpp"

#include <algorithm>
#include <atomic>
#include <mutex>

#if CDP_AUDIO_ALSA
  #include <alsa/asoundlib.h>
  #include <thread>
  #include <vector>
#elif CDP_AUDIO_MINIAUDIO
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
#endif

namespace cdp {

namespace {

std::mutex& deviceMutex() {
    static std::mutex mutex;
    return mutex;
}

std::string& chosenDevice() {
    static std::string device = "default";
    return device;
}

} // namespace

std::string audioDeviceName() {
    std::lock_guard<std::mutex> lock(deviceMutex());
    return chosenDevice();
}

void setAudioDeviceName(const std::string& device) {
    std::lock_guard<std::mutex> lock(deviceMutex());
    chosenDevice() = device.empty() ? "default" : device;
}

namespace {

#if CDP_AUDIO_ALSA

class AlsaOutput : public IPcmOutput {
public:
    explicit AlsaOutput(std::string device) : requested_(std::move(device)) {}
    ~AlsaOutput() override { close(); }

    bool open(IPcmSource& source, std::string& error) override {
        close();
        std::vector<std::string> candidates;
        if (requested_ == "default") {
            const std::string dac = detectUsbPlaybackDevice();
            if (!dac.empty()) {
                candidates.push_back(dac);
            }
        }
        candidates.push_back(requested_);
        for (const std::string& candidate : candidates) {
            if (configure(candidate, error)) {
                name_ = candidate;
                source_ = &source;
                running_ = true;
                failed_ = false;
                thread_ = std::thread(&AlsaOutput::run, this);
                return true;
            }
            ERROR_PRINT("ALSA: '%s' : %s\n", candidate.c_str(), error.c_str());
        }
        return false;
    }

    void close() override {
        running_ = false;
        if (thread_.joinable()) {
            thread_.join();   // au plus une période d'attente
        }
        if (pcm_) {
            snd_pcm_drop(pcm_);
            snd_pcm_close(pcm_);
            pcm_ = nullptr;
        }
        source_ = nullptr;
    }

    unsigned sampleRate() const override { return rate_; }
    unsigned latencyFrames() const override { return latency_; }
    bool failed() const override { return failed_; }
    std::string deviceName() const override { return name_; }

private:
    bool configure(const std::string& device, std::string& error) {
        // Non bloquant à l'ouverture : un périphérique occupé échoue aussitôt
        int result = snd_pcm_open(&pcm_, device.c_str(), SND_PCM_STREAM_PLAYBACK,
                                  SND_PCM_NONBLOCK);
        if (result < 0) {
            pcm_ = nullptr;
            error = snd_strerror(result);
            return false;
        }
        snd_pcm_nonblock(pcm_, 0);
        snd_pcm_hw_params_t* hardware = nullptr;
        snd_pcm_hw_params_alloca(&hardware);
        unsigned rate = kDefaultPcmRate;
        unsigned bufferUs = 80000, periodUs = 20000;
        // Sans rééchantillonnage d'ALSA, le taux obtenu est celui du matériel
        // le plus proche de 48 kHz ; le programme rééchantillonne lui-même
        result = snd_pcm_hw_params_any(pcm_, hardware);
        if (result >= 0) {
            snd_pcm_hw_params_set_rate_resample(pcm_, hardware, 0);
            result = snd_pcm_hw_params_set_access(pcm_, hardware,
                                                  SND_PCM_ACCESS_RW_INTERLEAVED);
        }
        if (result >= 0) {
            result = snd_pcm_hw_params_set_format(pcm_, hardware, SND_PCM_FORMAT_FLOAT);
        }
        if (result >= 0) {
            result = snd_pcm_hw_params_set_channels(pcm_, hardware, 2);
        }
        if (result >= 0) {
            result = snd_pcm_hw_params_set_rate_near(pcm_, hardware, &rate, nullptr);
        }
        if (result >= 0) {
            snd_pcm_hw_params_set_buffer_time_near(pcm_, hardware, &bufferUs, nullptr);
            snd_pcm_hw_params_set_period_time_near(pcm_, hardware, &periodUs, nullptr);
            result = snd_pcm_hw_params(pcm_, hardware);
        }
        snd_pcm_uframes_t buffer = 0, period = 0;
        if (result >= 0) {
            result = snd_pcm_get_params(pcm_, &buffer, &period);
        }
        if (result < 0 || rate == 0 || period == 0) {
            error = result < 0 ? snd_strerror(result) : "réglages refusés";
            snd_pcm_close(pcm_);
            pcm_ = nullptr;
            // Un périphérique « hw: » ne convertit pas : essai par « plughw: »
            if (device.rfind("hw:", 0) == 0) {
                return configure("plug" + device, error);
            }
            return false;
        }
        rate_ = rate;
        period_ = static_cast<size_t>(period);
        latency_ = static_cast<unsigned>(buffer);
        return true;
    }

    void run() {
        std::vector<float> block(period_ * 2);
        while (running_) {
            source_->render(block.data(), period_);
            size_t done = 0;
            int recoveries = 0;
            while (running_ && done < period_) {
                const snd_pcm_sframes_t written =
                    snd_pcm_writei(pcm_, block.data() + done * 2, period_ - done);
                if (written >= 0) {
                    done += static_cast<size_t>(written);
                } else if (++recoveries > 3 ||
                           snd_pcm_recover(pcm_, static_cast<int>(written), 1) < 0) {
                    failed_ = true;
                    return;
                }
            }
        }
    }

    std::string requested_;
    std::string name_;
    snd_pcm_t* pcm_{nullptr};
    IPcmSource* source_{nullptr};
    std::thread thread_;
    std::atomic<bool> running_{false};
    std::atomic<bool> failed_{false};
    unsigned rate_{kDefaultPcmRate};
    unsigned latency_{0};
    size_t period_{0};
};

#elif CDP_AUDIO_MINIAUDIO

class MiniaudioOutput : public IPcmOutput {
public:
    ~MiniaudioOutput() override { close(); }

    bool open(IPcmSource& source, std::string& error) override {
        close();
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 2;
        config.sampleRate = 0;   // taux natif du périphérique
        config.dataCallback = &MiniaudioOutput::data;
        config.notificationCallback = &MiniaudioOutput::notification;
        config.pUserData = this;
        source_ = &source;
        failed_ = false;
        closing_ = false;
        ma_result result = ma_device_init(nullptr, &config, &device_);
        if (result == MA_SUCCESS) {
            initialized_ = true;
            result = ma_device_start(&device_);
        }
        if (result != MA_SUCCESS) {
            error = ma_result_description(result);
            close();
            return false;
        }
        return true;
    }

    void close() override {
        closing_ = true;
        if (initialized_) {
            ma_device_uninit(&device_);
            initialized_ = false;
        }
        source_ = nullptr;
    }

    unsigned sampleRate() const override {
        return initialized_ ? device_.sampleRate : kDefaultPcmRate;
    }

    unsigned latencyFrames() const override {
        if (!initialized_ || device_.playback.internalSampleRate == 0) {
            return 0;
        }
        const unsigned long long frames =
            static_cast<unsigned long long>(device_.playback.internalPeriodSizeInFrames) *
            device_.playback.internalPeriods;
        return static_cast<unsigned>(frames * device_.sampleRate /
                                     device_.playback.internalSampleRate);
    }

    bool failed() const override { return failed_; }
    // Seul le périphérique par défaut est géré par ce backend ; miniaudio suit
    // ses changements
    std::string deviceName() const override { return "default"; }

private:
    static void data(ma_device* device, void* output, const void*, ma_uint32 frameCount) {
        auto* self = static_cast<MiniaudioOutput*>(device->pUserData);
        if (self->source_) {
            self->source_->render(static_cast<float*>(output), frameCount);
        }
    }

    static void notification(const ma_device_notification* event) {
        auto* self = static_cast<MiniaudioOutput*>(event->pDevice->pUserData);
        // Un arrêt non demandé : le périphérique a disparu
        if (event->type == ma_device_notification_type_stopped && !self->closing_) {
            self->failed_ = true;
        }
    }

    ma_device device_{};
    IPcmSource* source_{nullptr};
    bool initialized_{false};
    std::atomic<bool> failed_{false};
    std::atomic<bool> closing_{false};
};

#endif

} // namespace

std::unique_ptr<IPcmOutput> makeDevicePcmOutput(const std::string& device) {
#if CDP_AUDIO_ALSA
    return std::make_unique<AlsaOutput>(device.empty() ? "default" : device);
#elif CDP_AUDIO_MINIAUDIO
    (void)device;
    return std::make_unique<MiniaudioOutput>();
#endif
}

} // namespace cdp
