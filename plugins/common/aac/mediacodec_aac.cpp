// Décodeur AAC du système Android : MediaCodec du NDK (EF-AND-50).
// Le décodeur matériel ou logiciel du téléphone est utilisé tel quel ; le programme n'en
// embarque aucun.

#include "aac_decoder.h"

#include "src/runtime_log.h"

#include <media/NdkMediaCodec.h>
#include <media/NdkMediaFormat.h>

#include <cstring>

namespace cdpaac {

namespace {

constexpr const char* kMime = "audio/mp4a-latm";
constexpr int64_t kInputTimeoutUs = 20000;
constexpr int64_t kDrainTimeoutUs = 20000;
constexpr int kEncodingPcm16 = 2;
constexpr int kEncodingPcmFloat = 4;

struct CodecDeleter {
    void operator()(AMediaCodec* codec) const {
        if (codec) {
            AMediaCodec_stop(codec);
            AMediaCodec_delete(codec);
        }
    }
};

class MediaCodecAac final : public IAacDecoder {
public:
    ~MediaCodecAac() override { close(); }

    std::string name() const override { return "mediacodec"; }

    AacProbe probe() override {
        AacProbe result;
        AMediaCodec* codec = AMediaCodec_createDecoderByType(kMime);
        if (!codec) {
            result.detail = "aucun décodeur AAC déclaré par Android (MediaCodec)";
            return result;
        }
        AMediaCodec_delete(codec);
        result.available = true;
        result.profiles = kAacLc | kHeAac | kHeAacV2;
        result.detail = "MediaCodec (décodeur AAC du système)";
        return result;
    }

    bool open(const AacConfig& config, std::string& error) override {
        close();
        if (config.framing == AacFraming::Latm) {
            error = "MediaCodec ne décode pas le LATM";
            return false;
        }
        config_ = config;
        // Le décodeur est créé à la première trame : elle donne profil, fréquence et canaux
        return true;
    }

    bool decode(const uint8_t* data, size_t size, PcmBlock& out) override {
        out.clear();
        if (config_.framing == AacFraming::Latm) {
            return false;
        }
        if (config_.framing == AacFraming::Raw) {
            if (!ensureStarted(config_.extradata)) {
                return false;
            }
            return queue(data, size, 0) && collect(out, 0);
        }
        // ADTS : en-têtes retirés, les trames sont présentées brutes
        bool ok = true;
        while (size >= 7) {
            if (data[0] != 0xFF || (data[1] & 0xF6) != 0xF0) {
                runtime_log::warningf("mediacodec : en-tête ADTS invalide (%02X %02X)", data[0],
                                      data[1]);
                return false;
            }
            const size_t length = (static_cast<size_t>(data[3] & 3) << 11) |
                                  (static_cast<size_t>(data[4]) << 3) | (data[5] >> 5);
            const size_t header = (data[1] & 1) ? 7 : 9;
            if (length < header || length > size) {
                runtime_log::warningf("mediacodec : trame ADTS tronquée (%zu octets annoncés, %zu reçus)",
                                      length, size);
                return false;
            }
            if (!codec_) {
                int rate = config_.sampleRate;
                int channels = config_.channels;
                parseAdtsHeader(data, size, rate, channels);
                if (!ensureStarted(ascFromAdts(data, rate, channels))) {
                    return false;
                }
            }
            ok = queue(data + header, length - header, 0) && ok;
            data += length;
            size -= length;
        }
        return collect(out, 0) && ok;
    }

    bool drain(PcmBlock& out) override {
        out.clear();
        if (!codec_) {
            return true;   // aucune trame reçue
        }
        runtime_log::infof("mediacodec : fin de flux");
        if (!queue(nullptr, 0, AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM)) {
            return false;
        }
        bool ended = false;
        for (int guard = 0; guard < 100 && !ended; ++guard) {
            ended = collect(out, kDrainTimeoutUs) && endOfStream_;
        }
        return true;
    }

    void flush() override {
        if (codec_) {
            AMediaCodec_flush(codec_.get());
        }
        endOfStream_ = false;
    }

    void close() override {
        codec_.reset();
        endOfStream_ = false;
        firstOutput_ = false;
        rate_ = 0;
        channels_ = 0;
        encoding_ = kEncodingPcm16;
    }

private:
    // AudioSpecificConfig minimale : profil, fréquence, canaux (3 bits nuls)
    static std::vector<uint8_t> ascFromAdts(const uint8_t* adts, int rate, int channels) {
        static constexpr int kRates[] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                                         22050, 16000, 12000, 11025, 8000,  7350};
        unsigned rateIndex = (adts[2] >> 2) & 0x0F;
        for (unsigned i = 0; i < 13; ++i) {
            if (kRates[i] == rate) {
                rateIndex = i;
            }
        }
        const unsigned object = static_cast<unsigned>((adts[2] >> 6) + 1);
        unsigned layout = static_cast<unsigned>(((adts[2] & 1) << 2) | (adts[3] >> 6));
        if (layout == 0) {
            layout = static_cast<unsigned>(channels);
        }
        return {static_cast<uint8_t>((object << 3) | (rateIndex >> 1)),
                static_cast<uint8_t>(((rateIndex & 1) << 7) | (layout << 3))};
    }

    bool ensureStarted(const std::vector<uint8_t>& asc) {
        if (codec_) {
            return true;
        }
        if (asc.size() < 2) {
            return false;
        }
        AMediaCodec* codec = AMediaCodec_createDecoderByType(kMime);
        if (!codec) {
            return false;
        }
        AMediaFormat* format = AMediaFormat_new();
        AMediaFormat_setString(format, AMEDIAFORMAT_KEY_MIME, kMime);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, config_.sampleRate);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, config_.channels);
        AMediaFormat_setInt32(format, AMEDIAFORMAT_KEY_IS_ADTS, 0);
        AMediaFormat_setBuffer(format, "csd-0", asc.data(), asc.size());
        // Sortie en flottants si le système le permet (ignoré sinon : 16 bits)
        AMediaFormat_setInt32(format, "pcm-encoding", kEncodingPcmFloat);
        const bool ok = AMediaCodec_configure(codec, format, nullptr, nullptr, 0) == AMEDIA_OK &&
                        AMediaCodec_start(codec) == AMEDIA_OK;
        AMediaFormat_delete(format);
        if (!ok) {
            runtime_log::warningf("mediacodec : configuration refusée par le décodeur système");
            AMediaCodec_delete(codec);
            return false;
        }
        codec_.reset(codec);
        runtime_log::infof("mediacodec : démarré, ASC %02X%02X, %d Hz, %d canaux (indications du flux)",
                           asc[0], asc[1], config_.sampleRate, config_.channels);
        endOfStream_ = false;
        rate_ = config_.sampleRate;
        channels_ = config_.channels;
        return true;
    }

    bool queue(const uint8_t* data, size_t size, uint32_t flags) {
        for (int attempt = 0; attempt < 50; ++attempt) {
            const ssize_t index = AMediaCodec_dequeueInputBuffer(codec_.get(), kInputTimeoutUs);
            if (index < 0) {
                continue;
            }
            size_t capacity = 0;
            uint8_t* buffer = AMediaCodec_getInputBuffer(codec_.get(),
                                                         static_cast<size_t>(index), &capacity);
            if (!buffer || size > capacity) {
                AMediaCodec_queueInputBuffer(codec_.get(), static_cast<size_t>(index), 0, 0, 0,
                                             0);
                return false;
            }
            if (size) {
                std::memcpy(buffer, data, size);
            }
            return AMediaCodec_queueInputBuffer(codec_.get(), static_cast<size_t>(index), 0, size,
                                                0, flags) == AMEDIA_OK;
        }
        return false;
    }

    // Récupère le PCM prêt ; en cours de lecture, aucun délai d'attente
    bool collect(PcmBlock& out, int64_t timeoutUs) {
        if (!codec_) {
            return false;
        }
        for (int guard = 0; guard < 256; ++guard) {
            AMediaCodecBufferInfo info{};
            const ssize_t index = AMediaCodec_dequeueOutputBuffer(codec_.get(), &info, timeoutUs);
            if (index == AMEDIACODEC_INFO_TRY_AGAIN_LATER) {
                return true;
            }
            if (index == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                readFormat();
                continue;
            }
            if (index < 0) {
                continue;   // changement de tampons : rien à faire
            }
            size_t capacity = 0;
            const uint8_t* memory = AMediaCodec_getOutputBuffer(codec_.get(),
                                                                static_cast<size_t>(index),
                                                                &capacity);
            if (memory && info.size > 0 &&
                static_cast<size_t>(info.offset) + static_cast<size_t>(info.size) <= capacity) {
                append(memory + info.offset, static_cast<size_t>(info.size), out);
            }
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) {
                endOfStream_ = true;
            }
            if (!firstOutput_ && info.size > 0) {
                firstOutput_ = true;
                runtime_log::infof("mediacodec : premier PCM, %d Hz, %d canaux, %s", rate_,
                                   channels_, encoding_ == kEncodingPcmFloat ? "flottant" : "16 bits");
            }
            AMediaCodec_releaseOutputBuffer(codec_.get(), static_cast<size_t>(index), false);
            if (endOfStream_) {
                return true;
            }
        }
        return true;
    }

    void readFormat() {
        AMediaFormat* format = AMediaCodec_getOutputFormat(codec_.get());
        if (!format) {
            return;
        }
        int32_t value = 0;
        if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_SAMPLE_RATE, &value) && value > 0) {
            rate_ = value;
        }
        if (AMediaFormat_getInt32(format, AMEDIAFORMAT_KEY_CHANNEL_COUNT, &value) && value > 0) {
            channels_ = value;
        }
        runtime_log::infof("mediacodec : format de sortie %d Hz, %d canaux", rate_, channels_);
        encoding_ = AMediaFormat_getInt32(format, "pcm-encoding", &value) &&
                            value == kEncodingPcmFloat
                        ? kEncodingPcmFloat
                        : kEncodingPcm16;
        AMediaFormat_delete(format);
    }

    void append(const uint8_t* memory, size_t bytes, PcmBlock& out) {
        if (encoding_ == kEncodingPcmFloat) {
            const size_t count = bytes / sizeof(float);
            const size_t start = out.samples.size();
            out.samples.resize(start + count);
            std::memcpy(out.samples.data() + start, memory, count * sizeof(float));
        } else {
            const size_t count = bytes / sizeof(int16_t);
            out.samples.reserve(out.samples.size() + count);
            for (size_t i = 0; i < count; ++i) {
                int16_t sample = 0;
                std::memcpy(&sample, memory + i * sizeof(int16_t), sizeof(sample));
                out.samples.push_back(static_cast<float>(sample) / 32768.0f);
            }
        }
        out.sampleRate = rate_;
        out.channels = channels_;
    }

    AacConfig config_;
    std::unique_ptr<AMediaCodec, CodecDeleter> codec_;
    bool endOfStream_{false};
    bool firstOutput_{false};
    int rate_{0};
    int channels_{0};
    int encoding_{kEncodingPcm16};
};

} // namespace

std::unique_ptr<IAacDecoder> makeMediaCodecAac() {
    return std::make_unique<MediaCodecAac>();
}

} // namespace cdpaac
