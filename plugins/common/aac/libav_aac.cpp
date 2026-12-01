// AAC par libavcodec : celui du système (Linux) ou un FFmpeg complet installé par
// l'utilisateur (Windows). Les fonctions sont chargées à l'exécution. La version
// majeure doit être celle des en-têtes de compilation (structures partagées)
#include "aac_decoder.h"
#include "dynamic_library.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/mem.h>
}

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>

namespace cdpaac {

namespace {

struct Api {
    DynamicLibrary avutil;
    DynamicLibrary avcodec;
    decltype(&::avcodec_version) version{};
    decltype(&::avcodec_find_decoder_by_name) find{};
    decltype(&::avcodec_alloc_context3) allocContext{};
    decltype(&::avcodec_free_context) freeContext{};
    decltype(&::avcodec_open2) openCodec{};
    decltype(&::avcodec_send_packet) sendPacket{};
    decltype(&::avcodec_receive_frame) receiveFrame{};
    decltype(&::avcodec_flush_buffers) flushBuffers{};
    decltype(&::av_packet_alloc) packetAlloc{};
    decltype(&::av_packet_free) packetFree{};
    decltype(&::av_new_packet) newPacket{};
    decltype(&::av_packet_unref) packetUnref{};
    decltype(&::av_frame_alloc) frameAlloc{};
    decltype(&::av_frame_free) frameFree{};
    decltype(&::av_mallocz) mallocz{};

    bool complete{false};
    std::string detail;

    bool load(const std::filesystem::path& directory) {
#if CDP_OS_WINDOWS
        const std::string util = "avutil-" + std::to_string(LIBAVUTIL_VERSION_MAJOR) + ".dll";
        const std::string codec = "avcodec-" + std::to_string(LIBAVCODEC_VERSION_MAJOR) + ".dll";
#else
        const std::string util = "libavutil.so." + std::to_string(LIBAVUTIL_VERSION_MAJOR);
        const std::string codec = "libavcodec.so." + std::to_string(LIBAVCODEC_VERSION_MAJOR);
#endif
        const auto at = [&](const std::string& name) {
            return directory.empty() ? std::filesystem::path(name) : directory / name;
        };
        if (!avutil.open(at(util)) || !avcodec.open(at(codec))) {
            detail = codec + " introuvable";
            return false;
        }
        complete = avcodec.resolve(version, "avcodec_version") &&
                   avcodec.resolve(find, "avcodec_find_decoder_by_name") &&
                   avcodec.resolve(allocContext, "avcodec_alloc_context3") &&
                   avcodec.resolve(freeContext, "avcodec_free_context") &&
                   avcodec.resolve(openCodec, "avcodec_open2") &&
                   avcodec.resolve(sendPacket, "avcodec_send_packet") &&
                   avcodec.resolve(receiveFrame, "avcodec_receive_frame") &&
                   avcodec.resolve(flushBuffers, "avcodec_flush_buffers") &&
                   avcodec.resolve(packetAlloc, "av_packet_alloc") &&
                   avcodec.resolve(packetFree, "av_packet_free") &&
                   avcodec.resolve(newPacket, "av_new_packet") &&
                   avcodec.resolve(packetUnref, "av_packet_unref") &&
                   avutil.resolve(frameAlloc, "av_frame_alloc") &&
                   avutil.resolve(frameFree, "av_frame_free") &&
                   avutil.resolve(mallocz, "av_mallocz");
        if (!complete || (version() >> 16) != LIBAVCODEC_VERSION_MAJOR) {
            complete = false;
            detail = codec + " incompatible";
            return false;
        }
        detail = cdp::pathToUtf8(at(codec));
        return true;
    }
};

#if CDP_OS_WINDOWS
// Dossiers où chercher le FFmpeg de l'utilisateur. Celui du programme, compilé
// sans AAC, est écarté
std::vector<std::filesystem::path> searchDirectories(const std::string& configured) {
    if (!configured.empty()) {
        return {cdp::pathFromUtf8(configured)};
    }
    std::vector<std::filesystem::path> out;
    const wchar_t* path = _wgetenv(L"PATH");
    if (!path) {
        return out;
    }
    const std::filesystem::path own = cdp::executableDir();
    std::wstring list = path;
    size_t start = 0;
    while (start <= list.size()) {
        size_t end = list.find(L';', start);
        if (end == std::wstring::npos) {
            end = list.size();
        }
        const std::filesystem::path directory = list.substr(start, end - start);
        std::error_code code;
        const std::string name = "avcodec-" + std::to_string(LIBAVCODEC_VERSION_MAJOR) + ".dll";
        if (directory.is_absolute() && std::filesystem::exists(directory / name, code) &&
            !std::filesystem::equivalent(directory, own, code)) {
            out.push_back(directory);
        }
        start = end + 1;
    }
    return out;
}
#else
std::vector<std::filesystem::path> searchDirectories(const std::string&) {
    return {std::filesystem::path()};
}
#endif

// Bibliothèque qui contient le décodeur demandé ; chargée une seule fois
std::shared_ptr<Api> loadApi(const std::string& configured, const std::string& codec,
                             std::string& detail) {
    static std::mutex mutex;
    static std::map<std::string, std::shared_ptr<Api>> loaded;
    std::lock_guard<std::mutex> lock(mutex);
    const std::string key = configured + '|' + codec;
    const auto known = loaded.find(key);
    if (known != loaded.end()) {
        return known->second;
    }
    detail = "aucun FFmpeg avec le décodeur " + codec;
    for (const std::filesystem::path& directory : searchDirectories(configured)) {
        auto api = std::make_shared<Api>();
        if (!api->load(directory)) {
            detail = api->detail;
            continue;
        }
        if (api->find(codec.c_str())) {
            loaded[key] = api;
            return api;
        }
        detail = api->detail + " : décodeur " + codec + " absent";
    }
    return nullptr;
}

class LibavAac : public IAacDecoder {
public:
    LibavAac(std::string name, std::string codec, std::string directory)
        : name_(std::move(name)), codec_(std::move(codec)), directory_(std::move(directory)) {}
    ~LibavAac() override { close(); }

    std::string name() const override { return name_; }

    AacProbe probe() override {
        std::string detail;
        api_ = loadApi(directory_, codec_, detail);
        if (!api_) {
            return {false, 0, detail};
        }
        // Le décodeur natif et libfdk-aac lisent les trois profils
        return {true, kAacLc | kHeAac | kHeAacV2, api_->detail};
    }

    bool open(const AacConfig& config, std::string& error) override {
        close();
        if (!api_ && !probe().available) {
            error = "décodeur indisponible";
            return false;
        }
        // LATM : seul le décodeur natif dispose d'une variante
        const bool latm = config.framing == AacFraming::Latm;
        if (latm && codec_ != "aac") {
            error = "LATM non pris en charge";
            return false;
        }
        const AVCodec* codec = api_->find(latm ? "aac_latm" : codec_.c_str());
        context_ = codec ? api_->allocContext(codec) : nullptr;
        packet_ = api_->packetAlloc();
        frame_ = api_->frameAlloc();
        if (!context_ || !packet_ || !frame_) {
            error = "allocation du décodeur impossible";
            close();
            return false;
        }
        if (config.framing == AacFraming::Raw && !config.extradata.empty()) {
            context_->extradata = static_cast<uint8_t*>(
                api_->mallocz(config.extradata.size() + AV_INPUT_BUFFER_PADDING_SIZE));
            if (context_->extradata) {
                std::memcpy(context_->extradata, config.extradata.data(),
                            config.extradata.size());
                context_->extradata_size = static_cast<int>(config.extradata.size());
            }
        }
        if (api_->openCodec(context_, codec, nullptr) < 0) {
            error = "ouverture du décodeur impossible";
            close();
            return false;
        }
        return true;
    }

    bool decode(const uint8_t* data, size_t size, PcmBlock& out) override {
        out.clear();
        if (!context_ || api_->newPacket(packet_, static_cast<int>(size)) < 0) {
            return false;
        }
        std::memcpy(packet_->data, data, size);
        const int sent = api_->sendPacket(context_, packet_);
        api_->packetUnref(packet_);
        return sent >= 0 && receive(out);
    }

    bool drain(PcmBlock& out) override {
        out.clear();
        // Un paquet nul annonce la fin du flux
        return context_ && api_->sendPacket(context_, nullptr) >= 0 && receive(out);
    }

    void flush() override {
        if (context_) {
            api_->flushBuffers(context_);
        }
    }

    void close() override {
        if (api_) {
            if (context_) {
                api_->freeContext(&context_);
            }
            if (packet_) {
                api_->packetFree(&packet_);
            }
            if (frame_) {
                api_->frameFree(&frame_);
            }
        }
    }

private:
    bool receive(PcmBlock& out) {
        while (true) {
            const int result = api_->receiveFrame(context_, frame_);
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                return true;
            }
            if (result < 0 || !append(out)) {
                return false;
            }
        }
    }

    bool append(PcmBlock& out) {
        const int channels = frame_->ch_layout.nb_channels;
        if (channels < 1 || channels > 8) {
            return false;
        }
        out.channels = channels;
        out.sampleRate = frame_->sample_rate;
        const auto format = static_cast<AVSampleFormat>(frame_->format);
        const bool planar = format == AV_SAMPLE_FMT_FLTP || format == AV_SAMPLE_FMT_S16P;
        const bool floating = format == AV_SAMPLE_FMT_FLTP || format == AV_SAMPLE_FMT_FLT;
        if (!floating && format != AV_SAMPLE_FMT_S16 && format != AV_SAMPLE_FMT_S16P) {
            return false;
        }
        const size_t base = out.samples.size();
        out.samples.resize(base + static_cast<size_t>(frame_->nb_samples) * channels);
        for (int i = 0; i < frame_->nb_samples; ++i) {
            for (int c = 0; c < channels; ++c) {
                const uint8_t* plane = frame_->extended_data[planar ? c : 0];
                const int index = planar ? i : i * channels + c;
                out.samples[base + static_cast<size_t>(i) * channels + c] =
                    floating ? reinterpret_cast<const float*>(plane)[index]
                             : reinterpret_cast<const int16_t*>(plane)[index] / 32768.0f;
            }
        }
        return true;
    }

    std::string name_;
    std::string codec_;
    std::string directory_;
    std::shared_ptr<Api> api_;
    AVCodecContext* context_{nullptr};
    AVPacket* packet_{nullptr};
    AVFrame* frame_{nullptr};
};

} // namespace

std::unique_ptr<IAacDecoder> makeLibavAac(const std::string& name, const std::string& codec,
                                          const AacOptions& options) {
    return std::make_unique<LibavAac>(name, codec, options.ffmpegDir);
}

} // namespace cdpaac
