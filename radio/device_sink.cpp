#include "audio_sink.h"

#include "src/AudioOutput.hpp"

namespace webradio {

namespace {

class DeviceSink : public IAudioSink {
public:
    explicit DeviceSink(const std::string& device) : output_(device) {}

    bool open(std::string& error) override {
        if (!output_.isInitialized() && !output_.initialize()) {
            error = output_.lastError();
            return false;
        }
        return output_.prepare();
    }

    bool write(const int16_t* frames, size_t frameCount) override {
        size_t done = 0;
        int recoveries = 0;
        while (done < frameCount) {
            const long written = output_.write(frames + done * kOutputChannels, frameCount - done);
            if (written >= 0) {
                done += static_cast<size_t>(written);
            } else if (++recoveries > 3 || !output_.recover(written)) {
                return false;
            }
        }
        return true;
    }

    void close() override { output_.close(); }

private:
    AudioOutput output_;
};

} // namespace

std::unique_ptr<IAudioSink> makeDeviceSink(const std::string& device) {
    return std::make_unique<DeviceSink>(device);
}

} // namespace webradio
