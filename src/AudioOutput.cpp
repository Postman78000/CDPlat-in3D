#include "AudioOutput.hpp"
#include "Debug.hpp"
#include <cstdio>
#include <cerrno>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unistd.h>
#include <utility>
#include <vector>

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

std::string detectUsbPlaybackDevice() {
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
}

AudioOutput::AudioOutput(std::string deviceName)
    : pcm_handle_(nullptr), device_name_(std::move(deviceName)) {
}

AudioOutput::~AudioOutput() {
    close();
}

bool AudioOutput::initialize() {
    int err;
    snd_pcm_hw_params_t* hw_params;
    snd_pcm_sw_params_t* sw_params;

    std::vector<std::string> openCandidates;
    if (device_name_ == "default") {
        const std::string usbDevice = detectUsbPlaybackDevice();
        if (!usbDevice.empty()) {
            openCandidates.push_back(usbDevice);
        }
        openCandidates.push_back("default");
    } else {
        openCandidates.push_back(device_name_);
    }

    std::string selectedDevice;
    for (const std::string& candidate : openCandidates) {
        err = snd_pcm_open(&pcm_handle_, candidate.c_str(), SND_PCM_STREAM_PLAYBACK, 0);
        if (err >= 0) {
            selectedDevice = candidate;
            break;
        }
        ERROR_PRINT("ALSA: cannot open audio device '%s': %s\n", candidate.c_str(), snd_strerror(err));
    }

    if (!pcm_handle_) {
        return false;
    }
    device_name_ = selectedDevice;
    DEBUG_PRINT("ALSA: using audio device '%s'\n", device_name_.c_str());
    
    err = snd_pcm_hw_params_malloc(&hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot allocate hardware parameter structure: %s\n", snd_strerror(err));
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_any(pcm_handle_, hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot initialize hardware parameter structure: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_access(pcm_handle_, hw_params, SND_PCM_ACCESS_RW_INTERLEAVED);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set access type: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_format(pcm_handle_, hw_params, SND_PCM_FORMAT_S16_LE);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set sample format: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    unsigned int rate = SAMPLE_RATE;
    err = snd_pcm_hw_params_set_rate_near(pcm_handle_, hw_params, &rate, 0);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set sample rate: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    err = snd_pcm_hw_params_set_channels(pcm_handle_, hw_params, CHANNELS);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set channel count: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }

    unsigned int bufferTimeUs = 200000; // 200 ms
    unsigned int periodTimeUs = 50000;  // 50 ms
    snd_pcm_hw_params_set_buffer_time_near(pcm_handle_, hw_params, &bufferTimeUs, nullptr);
    snd_pcm_hw_params_set_period_time_near(pcm_handle_, hw_params, &periodTimeUs, nullptr);
    
    err = snd_pcm_hw_params(pcm_handle_, hw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set parameters: %s\n", snd_strerror(err));
        snd_pcm_hw_params_free(hw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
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
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }

    err = snd_pcm_sw_params_current(pcm_handle_, sw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot get current software parameters: %s\n", snd_strerror(err));
        snd_pcm_sw_params_free(sw_params);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }

    if (periodSize > 0) {
        snd_pcm_sw_params_set_avail_min(pcm_handle_, sw_params, periodSize);
    }
    if (bufferSize > periodSize && periodSize > 0) {
        snd_pcm_sw_params_set_start_threshold(pcm_handle_, sw_params, bufferSize - periodSize);
    }

    err = snd_pcm_sw_params(pcm_handle_, sw_params);
    snd_pcm_sw_params_free(sw_params);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot set software parameters: %s\n", snd_strerror(err));
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    err = snd_pcm_prepare(pcm_handle_);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot prepare audio interface for use: %s\n", snd_strerror(err));
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        return false;
    }
    
    // fprintf(stderr, "ALSA: audio device initialized (44100 Hz, 16-bit, stereo)\n");
    return true;
}

bool AudioOutput::setDevice(const std::string& deviceName) {
    if (deviceName.empty()) {
        return false;
    }

    if (device_name_ == deviceName && pcm_handle_) {
        return true;
    }

    close();
    device_name_ = deviceName;
    return initialize();
}

bool AudioOutput::prepare() {
    if (!pcm_handle_) {
        return false;
    }
    
    int err = snd_pcm_prepare(pcm_handle_);
    if (err < 0) {
        ERROR_PRINT("ALSA: cannot prepare audio interface: %s\n", snd_strerror(err));
        return false;
    }
    
    return true;
}

void AudioOutput::stop() {
    if (pcm_handle_) {
        snd_pcm_drop(pcm_handle_);
        DEBUG_PRINT("ALSA: audio stopped\n");
    }
}

void AudioOutput::close() {
    if (pcm_handle_) {
        snd_pcm_drop(pcm_handle_);
        snd_pcm_close(pcm_handle_);
        pcm_handle_ = nullptr;
        DEBUG_PRINT("ALSA: audio device closed\n");
    }
}

snd_pcm_sframes_t AudioOutput::write(const void* data, snd_pcm_uframes_t frames) {
    if (!pcm_handle_) {
        return -1;
    }
    return snd_pcm_writei(pcm_handle_, data, frames);
}

snd_pcm_sframes_t AudioOutput::recover(snd_pcm_sframes_t err) {
    if (!pcm_handle_) {
        return -1;
    }

    if (err == -EPIPE) {
        return snd_pcm_prepare(pcm_handle_);
    }

    if (err == -ESTRPIPE) {
        while ((err = snd_pcm_resume(pcm_handle_)) == -EAGAIN) {
            usleep(1000);
        }
        if (err < 0) {
            return snd_pcm_prepare(pcm_handle_);
        }
        return 0;
    }

    return err;
}
