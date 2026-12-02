#include "resampler.h"

extern "C" {
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
}

#include <algorithm>

namespace cdpusb {

Resampler::~Resampler() { reset(); }

void Resampler::reset() {
    swr_free(&context_);
    inputRate_ = 0;
    outputRate_ = 0;
}

bool Resampler::configure(int inputRate, int outputRate, std::vector<float>& out) {
    if (inputRate == inputRate_ && outputRate == outputRate_) {
        return true;
    }
    flush(out);
    if (inputRate <= 0 || outputRate <= 0) {
        return false;
    }
    if (inputRate != outputRate) {
        AVChannelLayout stereo{};
        av_channel_layout_default(&stereo, 2);
        if (swr_alloc_set_opts2(&context_, &stereo, AV_SAMPLE_FMT_FLT, outputRate, &stereo,
                                AV_SAMPLE_FMT_FLT, inputRate, 0, nullptr) < 0 ||
            swr_init(context_) < 0) {
            swr_free(&context_);
            return false;
        }
    }
    inputRate_ = inputRate;
    outputRate_ = outputRate;
    return true;
}

bool Resampler::process(const float* stereo, size_t frames, std::vector<float>& out) {
    if (!context_) {
        // Même fréquence : le son passe sans aucune modification
        out.insert(out.end(), stereo, stereo + frames * 2);
        return inputRate_ > 0;
    }
    const int room = swr_get_out_samples(context_, static_cast<int>(frames));
    if (room < 0) {
        return false;
    }
    const size_t base = out.size();
    out.resize(base + static_cast<size_t>(room) * 2);
    uint8_t* target = reinterpret_cast<uint8_t*>(out.data() + base);
    const uint8_t* source = reinterpret_cast<const uint8_t*>(stereo);
    const int done =
        swr_convert(context_, &target, room, &source, static_cast<int>(frames));
    out.resize(base + static_cast<size_t>(std::max(done, 0)) * 2);
    return done >= 0;
}

void Resampler::flush(std::vector<float>& out) {
    while (context_) {
        const size_t base = out.size();
        const int room = 4096;
        out.resize(base + room * 2);
        uint8_t* target = reinterpret_cast<uint8_t*>(out.data() + base);
        const int done = swr_convert(context_, &target, room, nullptr, 0);
        out.resize(base + static_cast<size_t>(std::max(done, 0)) * 2);
        if (done <= 0) {
            break;
        }
    }
    reset();
}

size_t Resampler::delayFrames() const {
    return context_ ? static_cast<size_t>(std::max<int64_t>(
                          0, swr_get_delay(context_, outputRate_)))
                    : 0;
}

} // namespace cdpusb
