#include "track_source.h"

#include "core/platform_paths.h"
#include "usb/io/native_path.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/channel_layout.h>
#include <libavutil/mathematics.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <sstream>

namespace cdpusb {

namespace {

constexpr int64_t kNoEnd = std::numeric_limits<int64_t>::max();
// Une clé n'est pas fiable (ENF-16) : seuls les fichiers locaux sont lus, par
// les seuls démultiplexeurs des formats annoncés
constexpr const char* kProtocols = "file";
constexpr const char* kFormats = "mp3,aac,ogg,flac,mov,mp4,m4a,3gp,3g2,mj2,wav,aiff,wv,ape";
constexpr int kMaxBadPackets = 50;
// Avant la position visée par un déplacement : le temps que le décodeur
// retrouve son état
constexpr double kSeekPrerollSeconds = 0.3;
// AAC : échantillons retenus tant que la fin exacte n'est pas connue
constexpr int kAacHoldback = 8192;

// Mise en stéréo flottante, sans changer la fréquence. Le mono est dupliqué ;
// le multicanal passe par le mixage standard de libswresample
class StereoConverter {
public:
    StereoConverter() = default;
    StereoConverter(const StereoConverter&) = delete;
    StereoConverter& operator=(const StereoConverter&) = delete;
    ~StereoConverter() { swr_free(&context_); }

    bool append(const uint8_t* const* data, int frames, AVSampleFormat format,
                const AVChannelLayout& layout, int rate, std::vector<float>& out) {
        const int channels = layout.nb_channels;
        if (channels < 1 || channels > 16 || frames < 0) {
            return false;
        }
        if (!context_ || format != format_ || channels != channels_ || rate != rate_) {
            swr_free(&context_);
            AVChannelLayout input{};
            if (layout.order == AV_CHANNEL_ORDER_UNSPEC) {
                av_channel_layout_default(&input, channels);
            } else {
                av_channel_layout_copy(&input, &layout);
            }
            AVChannelLayout output{};
            av_channel_layout_default(&output, channels == 1 ? 1 : 2);
            const bool ready =
                swr_alloc_set_opts2(&context_, &output, AV_SAMPLE_FMT_FLT, rate, &input, format,
                                    rate, 0, nullptr) >= 0 &&
                swr_init(context_) >= 0;
            av_channel_layout_uninit(&input);
            av_channel_layout_uninit(&output);
            if (!ready) {
                swr_free(&context_);
                return false;
            }
            format_ = format;
            channels_ = channels;
            rate_ = rate;
        }
        const int outChannels = channels == 1 ? 1 : 2;
        scratch_.resize(static_cast<size_t>(frames) * outChannels);
        uint8_t* target = reinterpret_cast<uint8_t*>(scratch_.data());
        const int done = swr_convert(context_, &target, frames,
                                     const_cast<const uint8_t**>(data), frames);
        if (done < 0) {
            return false;
        }
        if (outChannels == 2) {
            out.insert(out.end(), scratch_.begin(), scratch_.begin() + done * 2);
        } else {
            for (int i = 0; i < done; ++i) {
                out.push_back(scratch_[i]);
                out.push_back(scratch_[i]);
            }
        }
        return true;
    }

private:
    SwrContext* context_{nullptr};
    AVSampleFormat format_{AV_SAMPLE_FMT_NONE};
    int channels_{0};
    int rate_{0};
    std::vector<float> scratch_;
};

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return text;
}

void readTags(const AVDictionary* dictionary, std::map<std::string, std::string>& tags) {
    constexpr size_t kMaxValue = 1024;   // ENF-16
    const AVDictionaryEntry* entry = nullptr;
    while ((entry = av_dict_iterate(dictionary, entry)) != nullptr) {
        std::string value = entry->value ? entry->value : "";
        if (value.size() > kMaxValue) {
            value.resize(kMaxValue);
        }
        tags.emplace(upper(entry->key), value);
    }
}

// « 00000000 00000840 000001CA 00000000003F31F6 … » : amorçage, remplissage et
// nombre d'échantillons utiles, en hexadécimal
bool parseItunSmpb(const std::string& text, int64_t& priming, int64_t& count) {
    std::istringstream in(text);
    std::string fields[4];
    for (std::string& field : fields) {
        if (!(in >> field) || field.size() > 16 ||
            field.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
            return false;
        }
    }
    priming = static_cast<int64_t>(std::stoull(fields[1], nullptr, 16));
    count = static_cast<int64_t>(std::stoull(fields[3], nullptr, 16));
    return priming >= 0 && priming < (1 << 20) && count > 0 && count < (int64_t{1} << 40);
}

std::string codecLabel(AVCodecID id, const char* container) {
    switch (id) {
        case AV_CODEC_ID_MP3: return "MP3";
        case AV_CODEC_ID_FLAC: return "FLAC";
        case AV_CODEC_ID_VORBIS: return "VORBIS";
        case AV_CODEC_ID_OPUS: return "OPUS";
        case AV_CODEC_ID_ALAC: return "ALAC";
        case AV_CODEC_ID_WAVPACK: return "WAVPACK";
        case AV_CODEC_ID_APE: return "APE";
        case AV_CODEC_ID_AAC:
        case AV_CODEC_ID_AAC_LATM: return "AAC";
        default: break;
    }
    return std::string(container).find("aiff") != std::string::npos ? "AIFF" : "WAV";
}

bool isPcm(AVCodecID id) {
    return id >= AV_CODEC_ID_FIRST_AUDIO && id < AV_CODEC_ID_ADPCM_IMA_QT;
}

} // namespace

std::string formatLabel(const TrackInfo& info) {
    char text[64];
    if (info.bits > 0) {
        const int tenths = (info.sampleRate + 50) / 100;
        if (tenths % 10 == 0) {
            std::snprintf(text, sizeof(text), "%s %d/%d", info.codec.c_str(), info.bits,
                          tenths / 10);
        } else {
            std::snprintf(text, sizeof(text), "%s %d/%d.%d", info.codec.c_str(), info.bits,
                          tenths / 10, tenths % 10);
        }
    } else if (info.bitrateKbps > 0) {
        std::snprintf(text, sizeof(text), "%s %d kbps", info.codec.c_str(), info.bitrateKbps);
    } else {
        std::snprintf(text, sizeof(text), "%s", info.codec.c_str());
    }
    return text;
}

int aacDecoderDelay(const std::string& decoder) {
    // Mesuré par test_usb_audio (« retard mesuré ») ; 0 pour les autres
    (void)decoder;
    return 0;
}

// Rappels de AVIOContext : la lecture passe par le fil d'E/S
int readCallback(void* opaque, uint8_t* buffer, int size) {
    auto* reader = static_cast<BufferedReader*>(opaque);
    int count = 0;
    switch (reader->read(buffer, size, count)) {
        case BufferedReader::Status::Ok: return count;
        case BufferedReader::Status::Eof: return AVERROR_EOF;
        default: return AVERROR(EIO);
    }
}

int64_t seekCallback(void* opaque, int64_t offset, int whence) {
    auto* reader = static_cast<BufferedReader*>(opaque);
    if (whence & AVSEEK_SIZE) {
        return reader->size();
    }
    return reader->seek(offset, whence & ~AVSEEK_FORCE);
}

constexpr int kAvioBufferBytes = 32 * 1024;

struct TrackSource::Impl {
    std::unique_ptr<BufferedReader> reader;
    AVIOContext* avio{nullptr};
    AVFormatContext* format{nullptr};
    AVStream* stream{nullptr};
    int streamIndex{-1};
    AVCodecContext* codec{nullptr};
    AVPacket* packet{nullptr};
    AVFrame* frame{nullptr};
    StereoConverter converter;
    TrackInfo info;
    std::vector<float> ready;      // décodé, pas encore rendu
    bool demuxEnded{false};
    bool ended{false};
    bool broken{false};
    int badPackets{0};

    // Formats décodés par FFmpeg : trames à jeter après un déplacement
    int64_t startTime{0};          // en unités du flux
    int64_t firstStamp{0};         // premier paquet du fichier (AAC)
    int64_t seekTarget{-1};        // en échantillons ; -1 : aucun
    // Ogg Vorbis : FFmpeg (7.1 et 9.1) compte la première trame, vide, dans le
    // temps, puis retire autant à la fin du fichier. La découpe est faite ici :
    // la première trame est écartée et la durée annoncée est gardée en entier
    bool vorbisTrim{false};
    bool dropFrame{false};         // trame à écarter (début ou déplacement)
    int64_t vorbisShift{0};        // sa longueur au début du fichier
    int64_t vorbisLength{0};       // durée annoncée, en échantillons ; 0 : inconnue
    int64_t outputAt{0};           // position du prochain échantillon rendu

    // AAC
    cdpaac::AacDecoderChain* chain{nullptr};
    std::unique_ptr<cdpaac::IAacDecoder> aac;
    cdpaac::AacConfig aacConfig;
    cdpaac::AacProfile profile{cdpaac::kAacLc};
    int coreRate{0};               // fréquence annoncée par le conteneur
    int factor{1};                 // 2 : HE-AAC (SBR)
    int64_t basePriming{0};        // iTunSMPB, hors liste de montage
    int64_t smpbCount{0};          // 0 : pas d'iTunSMPB
    bool trimmed{false};           // conteneur qui donne début et fin exacts
    int64_t nextTime{0};           // temps du prochain échantillon décodé
    bool timeKnown{false};
    int64_t endTime{kNoEnd};
    int64_t lastPacketEnd{kNoEnd};
    int64_t keepFrom{0};           // début après un déplacement
    std::vector<float> held;       // à découper une fois la fin connue
    int64_t heldTime{0};           // temps du premier échantillon retenu

    ~Impl() {
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
        avformat_close_input(&format);
        if (avio) {
            av_freep(&avio->buffer);
            avio_context_free(&avio);
        }
        // `reader` est détruit ensuite : son fil d'E/S, s'il est bloqué, est abandonné
    }

    bool isAac() const {
        return stream && (stream->codecpar->codec_id == AV_CODEC_ID_AAC ||
                          stream->codecpar->codec_id == AV_CODEC_ID_AAC_LATM);
    }

    int64_t toCoreSamples(int64_t timestamp) const {
        return av_rescale_q(timestamp, stream->time_base, AVRational{1, coreRate});
    }

    // Paquet suivant du flux audio ; false : fin du fichier ou erreur
    bool nextPacket() {
        while (true) {
            const int result = av_read_frame(format, packet);
            if (result < 0) {
                if (reader && reader->stalled()) {
                    return false;          // réseau perdu : ni fin ni fichier abîmé
                }
                if (result != AVERROR_EOF) {
                    broken = ++badPackets > kMaxBadPackets;
                    if (!broken && result == AVERROR(EAGAIN)) {
                        continue;
                    }
                }
                return false;
            }
            if (packet->stream_index == streamIndex) {
                return true;
            }
            av_packet_unref(packet);
        }
    }

    // Retour au premier paquet du fichier. En MP4, la trame d'amorçage de l'AAC
    // précède l'instant 0 : viser le début du flux la sauterait
    bool rewind() {
        return av_seek_frame(format, streamIndex, std::min(firstStamp, startTime),
                             AVSEEK_FLAG_BACKWARD) >= 0 ||
               av_seek_frame(format, -1, 0, AVSEEK_FLAG_BYTE) >= 0;
    }

    // ------------------------------------------------ formats décodés par FFmpeg
    void receiveFrames() {
        while (avcodec_receive_frame(codec, frame) >= 0) {
            if (dropFrame) {
                dropFrame = false;
                if (vorbisShift == 0) {
                    vorbisShift = frame->nb_samples;
                }
                continue;
            }
            const size_t before = ready.size();
            if (!converter.append(const_cast<const uint8_t* const*>(frame->extended_data),
                                  frame->nb_samples, static_cast<AVSampleFormat>(frame->format),
                                  frame->ch_layout, frame->sample_rate, ready)) {
                broken = true;
                return;
            }
            if (seekTarget >= 0) {
                const int64_t stamp = frame->best_effort_timestamp;
                const int64_t at =
                    stamp == AV_NOPTS_VALUE
                        ? seekTarget
                        : av_rescale_q(stamp - startTime, stream->time_base,
                                       AVRational{1, info.sampleRate}) -
                              vorbisShift;
                const int64_t frames = static_cast<int64_t>(ready.size() - before) / 2;
                const int64_t drop = std::clamp<int64_t>(seekTarget - at, 0, frames);
                ready.erase(ready.begin() + before, ready.begin() + before + drop * 2);
                if (drop < frames) {
                    seekTarget = -1;
                    outputAt = at + drop;
                }
            }
            if (vorbisTrim && vorbisLength > 0 && seekTarget < 0) {
                // Rien au-delà de la durée annoncée : c'est du remplissage
                const int64_t added = static_cast<int64_t>(ready.size() - before) / 2;
                const int64_t kept =
                    std::clamp<int64_t>(vorbisLength - outputAt, 0, added);
                ready.resize(before + static_cast<size_t>(kept) * 2);
                outputAt += added;
            }
        }
    }

    void decodeFfmpeg() {
        if (!nextPacket()) {
            avcodec_send_packet(codec, nullptr);
            receiveFrames();
            ended = true;
            return;
        }
        const int sent = avcodec_send_packet(codec, packet);
        av_packet_unref(packet);
        if (sent < 0 && sent != AVERROR(EAGAIN)) {
            broken = ++badPackets > kMaxBadPackets;
            return;
        }
        badPackets = 0;
        receiveFrames();
    }

    // ------------------------------------------------ AAC
    bool openAac(std::string& error) {
        cdpaac::AacDecoderChain::Choice choice = chain->open(aacConfig, profile);
        if (!choice.decoder) {
            error = "aucun décodeur AAC utilisable";
            return false;
        }
        aac = std::move(choice.decoder);
        info.decoder = aac->name();
        return true;
    }

    // Ajoute un bloc décodé à la file à découper
    bool holdPcm(const cdpaac::PcmBlock& pcm) {
        if (pcm.samples.empty()) {
            return true;
        }
        if (pcm.sampleRate <= 0 || pcm.channels < 1 ||
            (info.sampleRate != 0 && pcm.sampleRate != info.sampleRate)) {
            return false;
        }
        info.sampleRate = pcm.sampleRate;
        const int frames = static_cast<int>(pcm.samples.size()) / pcm.channels;
        AVChannelLayout layout{};
        av_channel_layout_default(&layout, pcm.channels);
        const uint8_t* data = reinterpret_cast<const uint8_t*>(pcm.samples.data());
        if (held.empty()) {
            heldTime = nextTime;
        }
        const bool converted = converter.append(&data, frames, AV_SAMPLE_FMT_FLT, layout,
                                                pcm.sampleRate, held);
        av_channel_layout_uninit(&layout);
        nextTime += frames;
        return converted;
    }

    // Rend la partie utile de la file ; `all` : la fin est connue
    void releaseHeld(bool all) {
        const int64_t frames = static_cast<int64_t>(held.size()) / 2;
        const int64_t count = all ? frames : std::max<int64_t>(0, frames - kAacHoldback * factor);
        if (count <= 0) {
            return;
        }
        const int64_t from = std::clamp<int64_t>(keepFrom - heldTime, 0, count);
        const int64_t to = std::clamp<int64_t>(
            endTime == kNoEnd ? count : endTime - heldTime, from, count);
        ready.insert(ready.end(), held.begin() + from * 2, held.begin() + to * 2);
        held.erase(held.begin(), held.begin() + count * 2);
        heldTime += count;
    }

    void decodeAac() {
        cdpaac::PcmBlock pcm;
        if (!nextPacket()) {
            if (trimmed && smpbCount == 0 && lastPacketEnd != kNoEnd) {
                endTime = lastPacketEnd * factor;
            }
            if (aac->drain(pcm) && !holdPcm(pcm)) {
                broken = true;
            }
            releaseHeld(true);
            ended = true;
            return;
        }
        const int64_t stamp = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
        if (stamp != AV_NOPTS_VALUE && packet->duration > 0) {
            lastPacketEnd = toCoreSamples(stamp + packet->duration) - basePriming;
        }
        if (!timeKnown) {
            // Temps du premier échantillon rendu par le décodeur : négatif
            // pendant l'amorçage
            const int64_t first = stamp == AV_NOPTS_VALUE ? 0 : toCoreSamples(stamp);
            nextTime = (first - basePriming) * factor - aacDecoderDelay(aac->name());
            timeKnown = true;
        }
        const bool decoded =
            aac->decode(packet->data, static_cast<size_t>(packet->size), pcm);
        av_packet_unref(packet);
        if (!decoded || !holdPcm(pcm)) {
            broken = ++badPackets > kMaxBadPackets;
            return;
        }
        badPackets = 0;
        releaseHeld(false);
    }

    void resetAacTime() {
        keepFrom = 0;
        held.clear();
        timeKnown = false;
        lastPacketEnd = kNoEnd;
        endTime = smpbCount > 0 ? smpbCount * factor : kNoEnd;
    }

    bool decodeSome() {
        if (ended || broken) {
            return false;
        }
        if (aac) {
            decodeAac();
        } else {
            decodeFfmpeg();
        }
        return !broken;
    }
};

TrackSource::TrackSource() : impl_(std::make_unique<Impl>()) {}
TrackSource::~TrackSource() = default;

const TrackInfo& TrackSource::info() const { return impl_->info; }
bool TrackSource::failed() const { return impl_->broken && !stalled(); }
bool TrackSource::stalled() const { return impl_->reader && impl_->reader->stalled(); }

OpenResult TrackSource::open(const std::filesystem::path& file, cdpaac::AacDecoderChain& aac,
                             std::string& error, const SourceIo* io) {
    impl_ = std::make_unique<Impl>();
    Impl& s = *impl_;
    s.chain = &aac;

    AVDictionary* options = nullptr;
    av_dict_set(&options, "protocol_whitelist", kProtocols, 0);
    av_dict_set(&options, "format_whitelist", kFormats, 0);
    // « file: » : un nom de fichier ne peut pas désigner un autre protocole
    const std::string url = "file:" + cdp::pathToUtf8(file);
    if (io) {
        s.reader = std::make_unique<BufferedReader>(
            io->backend ? io->backend(file) : makeFileBackend(nativePath(file)), io->policy,
            io->cancel);
        if (!s.reader->open()) {
            av_dict_free(&options);
            error = s.reader->stalled() ? "reseau indisponible" : "fichier illisible";
            return s.reader->stalled() ? OpenResult::NetworkStalled : OpenResult::Unreadable;
        }
        auto* buffer = static_cast<unsigned char*>(av_malloc(kAvioBufferBytes));
        s.avio = buffer ? avio_alloc_context(buffer, kAvioBufferBytes, 0, s.reader.get(),
                                             &readCallback, nullptr, &seekCallback)
                        : nullptr;
        if (buffer && !s.avio) {
            av_free(buffer);
        }
        s.format = s.avio ? avformat_alloc_context() : nullptr;
        if (!s.format) {
            av_dict_free(&options);
            error = "memoire insuffisante";
            return OpenResult::Unreadable;
        }
        s.format->pb = s.avio;
        s.format->flags |= AVFMT_FLAG_CUSTOM_IO;
    }
    const int opened = avformat_open_input(&s.format, url.c_str(), nullptr, &options);
    av_dict_free(&options);
    if (opened < 0 || avformat_find_stream_info(s.format, nullptr) < 0) {
        if (s.reader && s.reader->stalled()) {
            error = "reseau indisponible";
            return OpenResult::NetworkStalled;
        }
        error = "fichier illisible";
        return OpenResult::Unreadable;
    }
    s.streamIndex = av_find_best_stream(s.format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (s.streamIndex < 0) {
        // Sans décodeur, la fréquence peut manquer : premier flux audio
        for (unsigned i = 0; i < s.format->nb_streams; ++i) {
            if (s.format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
                s.streamIndex = static_cast<int>(i);
                break;
            }
        }
    }
    if (s.streamIndex < 0) {
        error = "aucune piste audio";
        return OpenResult::NoAudio;
    }
    s.stream = s.format->streams[s.streamIndex];
    const AVCodecParameters& par = *s.stream->codecpar;
    s.startTime = s.stream->start_time == AV_NOPTS_VALUE ? 0 : s.stream->start_time;
    s.packet = av_packet_alloc();
    s.frame = av_frame_alloc();
    if (!s.packet || !s.frame) {
        error = "mémoire insuffisante";
        return OpenResult::Unreadable;
    }

    std::map<std::string, std::string> tags;
    readTags(s.format->metadata, tags);
    readTags(s.stream->metadata, tags);

    s.info.codec = codecLabel(par.codec_id, s.format->iformat->name);
    s.info.channels = par.ch_layout.nb_channels;
    const bool lossless = isPcm(par.codec_id) || par.codec_id == AV_CODEC_ID_FLAC ||
                          par.codec_id == AV_CODEC_ID_ALAC ||
                          par.codec_id == AV_CODEC_ID_WAVPACK ||
                          par.codec_id == AV_CODEC_ID_APE;
    if (lossless) {
        s.info.bits = par.bits_per_raw_sample > 0 ? par.bits_per_raw_sample
                                                  : par.bits_per_coded_sample;
        if (s.info.bits <= 0) {
            s.info.bits = 16;
        }
    }
    const int64_t bitrate = par.bit_rate > 0 ? par.bit_rate : s.format->bit_rate;
    s.info.bitrateKbps = static_cast<int>((bitrate + 500) / 1000);
    if (s.stream->duration != AV_NOPTS_VALUE && s.stream->duration > 0) {
        s.info.duration = s.stream->duration * av_q2d(s.stream->time_base);
    } else if (s.format->duration > 0) {
        s.info.duration = static_cast<double>(s.format->duration) / AV_TIME_BASE;
    }
    s.info.replayGain = readReplayGain(tags, par.codec_id == AV_CODEC_ID_OPUS);

    if (!s.isAac()) {
        const AVCodec* decoder = avcodec_find_decoder(par.codec_id);
        s.codec = decoder ? avcodec_alloc_context3(decoder) : nullptr;
        if (!s.codec || avcodec_parameters_to_context(s.codec, &par) < 0) {
            error = "aucun décodeur pour ce format";
            return OpenResult::Unreadable;
        }
        s.codec->pkt_timebase = s.stream->time_base;
        s.vorbisTrim = par.codec_id == AV_CODEC_ID_VORBIS &&
                       std::string(s.format->iformat->name) == "ogg";
        if (s.vorbisTrim) {
            s.codec->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
            s.dropFrame = true;
        }
        if (avcodec_open2(s.codec, decoder, nullptr) < 0) {
            error = "ouverture du décodeur impossible";
            return OpenResult::Unreadable;
        }
        s.info.sampleRate = s.codec->sample_rate;
        if (s.vorbisTrim && s.stream->duration > 0 && s.stream->duration != AV_NOPTS_VALUE) {
            s.vorbisLength = av_rescale_q(s.stream->duration, s.stream->time_base,
                                          AVRational{1, s.info.sampleRate});
        }
    } else {
        cdpaac::AacConfig& config = s.aacConfig;
        config.sampleRate = par.sample_rate > 0 ? par.sample_rate : 44100;
        config.channels = par.ch_layout.nb_channels > 0 ? par.ch_layout.nb_channels : 2;
        if (par.codec_id == AV_CODEC_ID_AAC_LATM) {
            config.framing = cdpaac::AacFraming::Latm;
        } else if (par.extradata_size >= 2) {
            config.framing = cdpaac::AacFraming::Raw;
            config.extradata.assign(par.extradata, par.extradata + par.extradata_size);
            const int object = par.extradata[0] >> 3;
            s.profile = object == 29 ? cdpaac::kHeAacV2
                        : object == 5 ? cdpaac::kHeAac
                                      : cdpaac::kAacLc;
        } else {
            config.framing = cdpaac::AacFraming::Adts;
        }
        s.coreRate = config.sampleRate;
        const std::string container = s.format->iformat->name;
        s.trimmed = container.find("mp4") != std::string::npos;

        // Début du flux : une liste de montage donne un temps négatif pendant
        // l'amorçage ; sinon iTunSMPB indique combien en retirer
        int64_t first = 0;
        std::vector<uint8_t> head;
        if (s.nextPacket()) {
            if (s.packet->pts != AV_NOPTS_VALUE) {
                first = s.toCoreSamples(s.packet->pts);
                s.firstStamp = s.packet->pts;
            }
            head.assign(s.packet->data, s.packet->data + s.packet->size);
            av_packet_unref(s.packet);
        }
        int rate = 0, channels = 0;
        if (config.framing == cdpaac::AacFraming::Adts &&
            cdpaac::parseAdtsHeader(head.data(), head.size(), rate, channels)) {
            s.coreRate = config.sampleRate = rate;
            config.channels = channels;
        }
        const auto smpb = tags.find("ITUNSMPB");
        int64_t priming = 0, count = 0;
        if (smpb != tags.end() && parseItunSmpb(smpb->second, priming, count)) {
            s.basePriming = first < 0 ? 0 : priming;
            s.smpbCount = count;
        }
        if (!s.openAac(error)) {
            return OpenResult::NoAacDecoder;
        }
    }
    if (!s.rewind()) {
        error = "retour au début impossible";
        return OpenResult::Unreadable;
    }
    if (s.aac) {
        s.resetAacTime();
    }

    // Le premier son donne la fréquence réelle (HE-AAC) et valide le fichier
    if (s.aac) {
        s.info.sampleRate = 0;
        cdpaac::PcmBlock pcm;
        // Décodage d'essai : la fréquence décodée est connue avant le premier
        // échantillon rendu
        int tries = 0;
        while (s.info.sampleRate == 0 && tries++ < 200 && s.nextPacket()) {
            if (s.aac->decode(s.packet->data, static_cast<size_t>(s.packet->size), pcm) &&
                !pcm.samples.empty()) {
                s.info.sampleRate = pcm.sampleRate;
            }
            av_packet_unref(s.packet);
        }
        if (s.info.sampleRate == 0 && s.aac->drain(pcm) && !pcm.samples.empty()) {
            s.info.sampleRate = pcm.sampleRate;
        }
        s.factor = std::max(1, (s.info.sampleRate + s.coreRate / 2) / s.coreRate);
        s.aac.reset();
        if (s.info.sampleRate == 0 || !s.openAac(error) || !s.rewind()) {
            error = "aucun son décodé";
            return OpenResult::Unreadable;
        }
        s.badPackets = 0;
        s.resetAacTime();
        if (s.smpbCount > 0) {
            s.info.duration = static_cast<double>(s.smpbCount) / s.coreRate;
        }
    }
    while (s.ready.empty() && s.decodeSome()) {
    }
    if (s.broken || s.ready.empty() || s.info.sampleRate <= 0) {
        error = "aucun son décodé";
        return OpenResult::Unreadable;
    }
    return OpenResult::Ok;
}

bool TrackSource::read(std::vector<float>& stereo) {
    Impl& s = *impl_;
    while (s.ready.empty() && s.decodeSome()) {
    }
    if (s.ready.empty()) {
        return false;
    }
    stereo.insert(stereo.end(), s.ready.begin(), s.ready.end());
    s.ready.clear();
    return true;
}

bool TrackSource::seek(double seconds) {
    Impl& s = *impl_;
    if (!s.stream || s.info.sampleRate <= 0) {
        return false;
    }
    const double target = std::max(0.0, seconds);
    const double before = std::max(0.0, target - kSeekPrerollSeconds);
    const int64_t stamp =
        s.startTime + static_cast<int64_t>(before / av_q2d(s.stream->time_base));
    if (target <= 0 ? !s.rewind()
                    : av_seek_frame(s.format, s.streamIndex, stamp, AVSEEK_FLAG_BACKWARD) < 0) {
        return false;
    }
    s.ready.clear();
    s.ended = false;
    s.broken = false;
    s.badPackets = 0;
    const int64_t frame = static_cast<int64_t>(std::llround(target * s.info.sampleRate));
    if (s.aac) {
        // Le décodeur repart de zéro : après une vidange il doit être rouvert
        std::string error;
        s.aac.reset();
        if (!s.openAac(error)) {
            s.broken = true;
            return false;
        }
        s.resetAacTime();
        s.keepFrom = frame;
    } else {
        avcodec_flush_buffers(s.codec);
        s.seekTarget = target <= 0 ? -1 : frame;
        s.dropFrame = s.vorbisTrim;
        s.outputAt = 0;
    }
    return true;
}

} // namespace cdpusb
