#ifndef AUDIO_OUTPUT_HPP
#define AUDIO_OUTPUT_HPP

#include <alsa/asoundlib.h>
#include <string>

class AudioOutput {
public:
    explicit AudioOutput(std::string deviceName = "default");
    ~AudioOutput();

    bool initialize();
    void close();
    bool prepare();
    void stop();
    bool setDevice(const std::string& deviceName);
    const std::string& getDevice() const { return device_name_; }
    snd_pcm_sframes_t write(const void* data, snd_pcm_uframes_t frames);
    snd_pcm_sframes_t recover(snd_pcm_sframes_t err);
    bool isInitialized() const { return pcm_handle_ != nullptr; }

private:
    static constexpr unsigned int SAMPLE_RATE = 44100;
    static constexpr unsigned int CHANNELS = 2;
    
    snd_pcm_t* pcm_handle_;
    std::string device_name_;
};

#endif // AUDIO_OUTPUT_HPP
