#include "stream_player.h"

#include "core/equalizer.h"
#include "core/volume_law.h"

#include "playlist.h"
#include "station_directory.h"
#include "text.h"
#include "src/runtime_log.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/log.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace webradio {

namespace {

constexpr size_t kChunkFrames = kOutputRate / 20;   // 50 ms
constexpr int kMaxDecodeErrors = 5;

// Messages d'avertissement et d'erreur de FFmpeg (HTTP, TLS, démultiplexage) dans le journal.
// Ceux qui contiennent une adresse sont écartés : elles ne sont jamais journalisées
void onFfmpegLog(void*, int level, const char* format, va_list args) {
    if (level > AV_LOG_WARNING) {
        return;
    }
    char text[512];
    va_list copy;
    va_copy(copy, args);
    vsnprintf(text, sizeof(text), format, copy);
    va_end(copy);
    std::string line = text;
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) {
        line.pop_back();
    }
    if (line.empty() || line.find("://") != std::string::npos) {
        return;
    }
    runtime_log::warningf("ffmpeg : %s", line.c_str());
}

double seconds(std::chrono::steady_clock::duration duration) {
    return std::chrono::duration<double>(duration).count();
}

std::string upper(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return text;
}

struct Interrupt {
    const std::atomic<unsigned>* generation;
    const std::atomic<bool>* quit;
    unsigned expected;
    std::chrono::steady_clock::time_point deadline;
};

// Abandonne les lectures réseau : station changée ou serveur muet
int onInterrupt(void* opaque) {
    const auto* interrupt = static_cast<Interrupt*>(opaque);
    return interrupt->quit->load() || interrupt->generation->load() != interrupt->expected ||
                   std::chrono::steady_clock::now() > interrupt->deadline
               ? 1
               : 0;
}

// Conversion vers le format de la sortie ; reconfigurée si l'entrée change
class Resampler {
public:
    ~Resampler() { swr_free(&context_); }

    // `planes` : un pointeur par canal (formats planaires) ou un seul
    bool convert(const uint8_t* const* planes, int frames, AVSampleFormat format, int rate,
                 int channels, std::vector<int16_t>& out) {
        out.clear();
        if (frames <= 0) {
            return true;
        }
        if (rate <= 0 || channels <= 0 || channels > 8) {
            return false;
        }
        if (!context_ || format != format_ || rate != rate_ || channels != channels_) {
            swr_free(&context_);
            AVChannelLayout input;
            av_channel_layout_default(&input, channels);
            const AVChannelLayout output = AV_CHANNEL_LAYOUT_STEREO;
            if (swr_alloc_set_opts2(&context_, &output, AV_SAMPLE_FMT_S16, kOutputRate, &input,
                                    format, rate, 0, nullptr) < 0 ||
                swr_init(context_) < 0) {
                swr_free(&context_);
                return false;
            }
            format_ = format;
            rate_ = rate;
            channels_ = channels;
        }
        const int room = swr_get_out_samples(context_, frames);
        if (room <= 0) {
            return room == 0;
        }
        out.resize(static_cast<size_t>(room) * kOutputChannels);
        uint8_t* destination = reinterpret_cast<uint8_t*>(out.data());
        const int produced = swr_convert(context_, &destination, room,
                                         const_cast<const uint8_t**>(planes), frames);
        if (produced < 0) {
            return false;
        }
        out.resize(static_cast<size_t>(produced) * kOutputChannels);
        return true;
    }

private:
    SwrContext* context_{nullptr};
    AVSampleFormat format_{AV_SAMPLE_FMT_NONE};
    int rate_{0};
    int channels_{0};
};

std::string codecLabel(AVCodecID id) {
    switch (id) {
        case AV_CODEC_ID_MP3: return "MP3";
        case AV_CODEC_ID_AAC:
        case AV_CODEC_ID_AAC_LATM: return "AAC";
        case AV_CODEC_ID_VORBIS: return "OGG";
        case AV_CODEC_ID_OPUS: return "OPUS";
        case AV_CODEC_ID_FLAC: return "FLAC";
        default: return upper(avcodec_get_name(id));
    }
}

} // namespace

const char* streamStateName(StreamState state) {
    switch (state) {
        case StreamState::Stopped: return "stopped";
        case StreamState::Connecting: return "connecting";
        case StreamState::Buffering: return "buffering";
        case StreamState::Live: return "live";
        case StreamState::Paused: return "paused";
        case StreamState::Error: return "error";
        case StreamState::Offline: return "offline";
        case StreamState::NoDecoder: return "no_decoder";
    }
    return "";
}

const char* streamStateText(StreamState state) {
    switch (state) {
        case StreamState::Stopped: return "ARR\xC3\x8AT";
        case StreamState::Connecting: return "CONNEXION...";
        case StreamState::Buffering: return "MISE EN TAMPON";
        case StreamState::Live: return "EN DIRECT";
        case StreamState::Paused: return "PAUSE";
        case StreamState::Error: return "STATION INJOIGNABLE";
        case StreamState::Offline: return "HORS LIGNE";
        case StreamState::NoDecoder: return "D\xC3\x89""CODEUR AAC ABSENT";
    }
    return "";
}

float StreamPlayer::gainFor(int volume, bool muted) {
    return cdp::volumeGain(volume, muted);
}

StreamPlayer::StreamPlayer(IAudioSink& sink, AacDecoderChain& aac, const Options& options,
                           Callbacks callbacks)
    : sink_(sink), aac_(aac), options_(options), callbacks_(std::move(callbacks)) {
    av_log_set_callback(onFfmpegLog);
    capacity_ = std::max<size_t>(kChunkFrames * 4,
                                 static_cast<size_t>(options_.bufferCapacityS * kOutputRate));
    ring_.resize(capacity_ * kOutputChannels);
    receiveThread_ = std::thread([this] { receiveLoop(); });
    outputThread_ = std::thread([this] { outputLoop(); });
}

StreamPlayer::~StreamPlayer() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
        ++generation_;
    }
    wake_.notify_all();
    receiveThread_.join();
    outputThread_.join();
}

void StreamPlayer::command(bool play, StreamState state) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        wantPlay_ = play;
        ++generation_;
        if (state_ == StreamState::Live) {
            listened_ += seconds(Clock::now() - liveSince_);
        }
        state_ = state;
        streaming_ = false;
        rateRatio_ = 0;
        underruns_.clear();
        clearBuffer();
    }
    wake_.notify_all();
    if (callbacks_.state) {
        callbacks_.state(state);
    }
}

void StreamPlayer::play(const Station& station) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (station.uuid != station_.uuid) {
            listened_ = 0;
            liveSince_ = Clock::now();
        }
        station_ = station;
        info_ = StreamInfo{};
    }
    command(true, StreamState::Connecting);
}

void StreamPlayer::pause() { command(false, StreamState::Paused); }

void StreamPlayer::stop() { command(false, StreamState::Stopped); }

void StreamPlayer::setVolume(int volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    volume_ = std::clamp(volume, 0, 100);
}

void StreamPlayer::setMuted(bool muted) {
    std::lock_guard<std::mutex> lock(mutex_);
    muted_ = muted;
}

int StreamPlayer::underrunsLocked(Clock::time_point now) const {
    while (!underruns_.empty() && seconds(now - underruns_.front()) > 60) {
        underruns_.pop_front();
    }
    return static_cast<int>(underruns_.size());
}

StreamSnapshot StreamPlayer::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const Clock::time_point now = Clock::now();
    StreamSnapshot out;
    out.state = state_;
    out.bufferSeconds = static_cast<double>(queued_) / kOutputRate;
    out.bufferPercent = static_cast<int>(queued_ * 100 / capacity_);
    out.underruns = underrunsLocked(now);
    out.rateRatio = rateRatio_;
    out.listenSeconds =
        listened_ + (state_ == StreamState::Live ? seconds(now - liveSince_) : 0.0);
    return out;
}

bool StreamPlayer::waitReleased(int timeoutMs) {
    std::unique_lock<std::mutex> lock(mutex_);
    return wake_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                          [this] { return !wantPlay_ && receiveIdle_ && !sinkOpen_; });
}

void StreamPlayer::clearBuffer() {
    readIndex_ = 0;
    queued_ = 0;
}

void StreamPlayer::setState(unsigned generation, StreamState state) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!current(generation) || state_ == state) {
            return;
        }
        if (state_ == StreamState::Live) {
            listened_ += seconds(Clock::now() - liveSince_);
        }
        if (state == StreamState::Live) {
            liveSince_ = Clock::now();
        }
        state_ = state;
    }
    wake_.notify_all();
    if (callbacks_.state) {
        callbacks_.state(state);
    }
}

void StreamPlayer::publishInfo(unsigned generation, const StreamInfo& info) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!current(generation) || info == info_) {
            return;
        }
        info_ = info;
    }
    if (callbacks_.info) {
        callbacks_.info(info);
    }
}

bool StreamPlayer::push(unsigned generation, const int16_t* frames, size_t count) {
    size_t done = 0;
    std::unique_lock<std::mutex> lock(mutex_);
    while (done < count) {
        wake_.wait(lock, [&] { return !current(generation) || queued_ < capacity_; });
        if (!current(generation)) {
            return false;
        }
        const size_t writeIndex = (readIndex_ + queued_) % capacity_;
        const size_t chunk =
            std::min({count - done, capacity_ - queued_, capacity_ - writeIndex});
        std::memcpy(ring_.data() + writeIndex * kOutputChannels,
                    frames + done * kOutputChannels,
                    chunk * kOutputChannels * sizeof(int16_t));
        queued_ += chunk;
        done += chunk;
        wake_.notify_all();
    }
    return true;
}

bool StreamPlayer::sleepFor(unsigned generation, double duration) {
    std::unique_lock<std::mutex> lock(mutex_);
    wake_.wait_for(lock, std::chrono::duration<double>(duration),
                   [&] { return !current(generation); });
    return current(generation);
}

// ------------------------------------------------------------------ sortie
void StreamPlayer::outputLoop() {
    std::vector<int16_t> chunk(kChunkFrames * kOutputChannels);
    const size_t startFrames = std::min(
        capacity_, static_cast<size_t>(options_.bufferStartS * kOutputRate));
    bool sinkFailed = false;
    cdp::Equalizer equalizer(cdp::equalizerSettings(cdp::EqDevice::Tuner));
    while (true) {
        unsigned generation = 0;
        float gain = 0;
        size_t frames = 0;
        StreamState announce = StreamState::Stopped;
        bool changeState = false;
        bool open = false;
        bool release = false;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock, std::chrono::milliseconds(50), [&] {
                return quit_.load() || (sinkOpen_ && !wantPlay_) ||
                       (state_ == StreamState::Live && queued_ >= kChunkFrames) ||
                       (state_ == StreamState::Buffering && queued_ >= startFrames);
            });
            if (quit_) {
                break;
            }
            generation = generation_.load();
            if (!wantPlay_) {
                release = sinkOpen_;
                sinkFailed = false;
            } else if (state_ == StreamState::Buffering && queued_ >= startFrames) {
                announce = StreamState::Live;
                changeState = true;
                open = !sinkOpen_;
            } else if (state_ == StreamState::Live && queued_ < kChunkFrames) {
                // Sous-alimentation : silence jusqu'au seuil de démarrage
                if (streaming_) {
                    underruns_.push_back(Clock::now());
                    announce = StreamState::Buffering;
                    changeState = true;
                }
            } else if (state_ == StreamState::Live) {
                frames = kChunkFrames;
                for (size_t done = 0; done < frames;) {
                    const size_t part = std::min(frames - done, capacity_ - readIndex_);
                    std::memcpy(chunk.data() + done * kOutputChannels,
                                ring_.data() + readIndex_ * kOutputChannels,
                                part * kOutputChannels * sizeof(int16_t));
                    readIndex_ = (readIndex_ + part) % capacity_;
                    done += part;
                }
                queued_ -= frames;
                gain = gainFor(volume_, muted_);
                open = !sinkOpen_;
            }
        }
        if (release) {
            sink_.close();
            {
                std::lock_guard<std::mutex> lock(mutex_);
                sinkOpen_ = false;
            }
            wake_.notify_all();
            continue;
        }
        if (open) {
            std::string error;
            if (sink_.open(error)) {
                std::lock_guard<std::mutex> lock(mutex_);
                sinkOpen_ = true;
            } else {
                if (!sinkFailed) {
                    runtime_log::errorf("tuner : sortie audio indisponible : %s", error.c_str());
                    sinkFailed = true;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
        }
        if (changeState) {
            setState(generation, announce);
        }
        if (frames > 0) {
            // Egaliseur, avant le volume (le spectre reste avant lui, plus bas)
            if (cdp::equalizerSettings(cdp::EqDevice::Tuner).active()) {
                equalizer.process(chunk.data(), frames, static_cast<unsigned>(kOutputRate));
            }
            for (int16_t& sample : chunk) {
                sample = static_cast<int16_t>(std::lround(sample * gain));
            }
            if (callbacks_.pcm && current(generation)) {
                callbacks_.pcm(chunk.data(), frames);
            }
            bool written = false;
            bool usable = false;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                usable = sinkOpen_;
            }
            if (usable) {
                written = sink_.write(chunk.data(), frames);
                if (!written) {
                    sink_.close();
                    std::lock_guard<std::mutex> lock(mutex_);
                    sinkOpen_ = false;
                }
            }
            if (!written) {
                // Sans périphérique, le flux continue au rythme réel
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            wake_.notify_all();
        }
    }
    if (sinkOpen_) {
        sink_.close();
    }
}

// ------------------------------------------------------------------ réception
void StreamPlayer::receiveLoop() {
    unsigned handled = 0;
    while (true) {
        unsigned generation = 0;
        Station station;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            receiveIdle_ = true;
            wake_.notify_all();
            wake_.wait(lock, [&] {
                return quit_.load() || (wantPlay_ && generation_.load() != handled);
            });
            if (quit_) {
                return;
            }
            receiveIdle_ = false;
            generation = handled = generation_.load();
            station = station_;
        }
        runStation(generation, std::move(station));
    }
}

void StreamPlayer::runStation(unsigned generation, Station station) {
    bool everConnected = false;
    bool refreshed = false;
    int failures = 0;
    size_t delay = 0;
    while (current(generation) && !quit_) {
        const Outcome outcome = runStream(generation, station);
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (current(generation)) {
                streaming_ = false;
            }
        }
        if (!current(generation) || outcome == Outcome::Aborted) {
            return;
        }
        if (outcome == Outcome::NoDecoder) {
            setState(generation, StreamState::NoDecoder);
            if (callbacks_.decoderMissing && current(generation)) {
                callbacks_.decoderMissing();
            }
            return;
        }
        const bool online = !callbacks_.online || callbacks_.online();
        if (outcome == Outcome::Cut) {
            everConnected = true;
            failures = 0;
            delay = 0;
        } else if (online) {
            ++failures;
        }
        // Une station jamais jointe est abandonnée après les essais prévus et
        // un dernier avec l'adresse à jour de l'annuaire. Une coupure, elle, est
        // retentée sans limite
        if (!everConnected && online && failures >= options_.failuresBeforeRefresh) {
            if (!refreshed) {
                refreshed = true;
                Station updated;
                if (callbacks_.refresh && callbacks_.refresh(station.uuid, updated) &&
                    updated.valid()) {
                    station = updated;
                }
            } else {
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (current(generation)) {
                        clearBuffer();
                    }
                }
                setState(generation, StreamState::Error);
                return;
            }
        }
        // Le tampon restant est joué avant d'annoncer la reconnexion
        while (current(generation)) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                if (state_ != StreamState::Live || queued_ < kChunkFrames) {
                    clearBuffer();
                    break;
                }
            }
            sleepFor(generation, 0.05);
        }
        setState(generation, online ? StreamState::Connecting : StreamState::Offline);
        const std::vector<double>& delays = options_.retryDelaysS;
        const double wait = delays.empty() ? 2.0 : delays[std::min(delay, delays.size() - 1)];
        ++delay;
        if (!sleepFor(generation, wait)) {
            return;
        }
    }
}

StreamPlayer::Outcome StreamPlayer::runStream(unsigned generation, const Station& station) {
    std::string url = station.playUrl();
    if (isPlaylistUrl(url) && callbacks_.fetch) {
        std::string content;
        if (!callbacks_.fetch(url, content)) {
            return Outcome::OpenFailed;
        }
        url = firstPlaylistEntry(content);
    }
    if (!isWebUrl(url) && !options_.allowFiles) {
        return Outcome::OpenFailed;
    }

    const auto timeout = std::chrono::seconds(options_.timeoutS);
    Interrupt interrupt{&generation_, &quit_, generation, Clock::now() + timeout};
    AVFormatContext* format = avformat_alloc_context();
    if (!format) {
        return Outcome::OpenFailed;
    }
    format->interrupt_callback = {onInterrupt, &interrupt};
    AVDictionary* options = nullptr;
    av_dict_set(&options, "user_agent", userAgent(), 0);
    av_dict_set(&options, "icy", "1", 0);
    av_dict_set_int(&options, "rw_timeout", static_cast<int64_t>(options_.timeoutS) * 1000000, 0);
    // Une adresse de l'annuaire ne doit jamais faire lire un fichier local
    av_dict_set(&options, "protocol_whitelist",
                options_.allowFiles ? "file,http,https,tcp,tls,crypto,httpproxy,data"
                                    : "http,https,tcp,tls,crypto,httpproxy,data",
                0);
    // Android : FFmpeg ignore SSL_CERT_FILE, le fichier des certificats du système lui est
    // donc remis par son option (voir android_main.cpp)
    if (const char* caFile = std::getenv("SSL_CERT_FILE"); caFile && caFile[0] != '\0') {
        av_dict_set(&options, "ca_file", caFile, 0);
    }
    av_dict_set(&options, "probesize", "131072", 0);
    av_dict_set(&options, "analyzeduration", "1500000", 0);

    AVCodecContext* decoder = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    std::unique_ptr<IAacDecoder> aac;
    const auto finish = [&](Outcome outcome) {
        aac.reset();
        avcodec_free_context(&decoder);
        av_packet_free(&packet);
        av_frame_free(&frame);
        av_dict_free(&options);
        avformat_close_input(&format);
        return current(generation) && !quit_ ? outcome : Outcome::Aborted;
    };

    // avformat_open_input libère le contexte en cas d'échec
    const Clock::time_point openStart = Clock::now();
    const int openResult = avformat_open_input(&format, url.c_str(), nullptr, &options);
    if (openResult < 0) {
        char reason[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(openResult, reason, sizeof(reason));
        runtime_log::warningf("tuner : ouverture du flux impossible (%s, code %d) après %.1f s",
                              reason, openResult, seconds(Clock::now() - openStart));
        return finish(Outcome::OpenFailed);
    }
    runtime_log::infof("tuner : flux ouvert en %.1f s (%s)", seconds(Clock::now() - openStart),
                       format->iformat ? format->iformat->name : "?");
    interrupt.deadline = Clock::now() + timeout;
    // AAC brut : sans décodeur, FFmpeg lirait jusqu'à sa limite d'analyse (une
    // quinzaine de secondes de radio) sans trouver la fréquence, que les
    // en-têtes ADTS donnent au décodeur. L'analyse est donc omise
    const bool rawAac = format->iformat && std::strcmp(format->iformat->name, "aac") == 0 &&
                        format->nb_streams > 0;
    const Clock::time_point probeStart = Clock::now();
    if (!rawAac && avformat_find_stream_info(format, nullptr) < 0 && format->nb_streams == 0) {
        runtime_log::warningf("tuner : analyse du flux impossible après %.1f s",
                              seconds(Clock::now() - probeStart));
        return finish(Outcome::OpenFailed);
    }
    runtime_log::infof("tuner : flux analysé en %.1f s%s", seconds(Clock::now() - probeStart),
                       rawAac ? " (AAC brut, analyse omise)" : "");
    int index = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    // av_find_best_stream écarte les flux à la fréquence inconnue, comme l'AAC
    // sans décodeur : le premier flux audio est alors pris
    for (unsigned i = 0; index < 0 && i < format->nb_streams; ++i) {
        if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            index = static_cast<int>(i);
        }
    }
    if (index < 0) {
        return finish(Outcome::OpenFailed);
    }
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        if (static_cast<int>(i) != index) {
            format->streams[i]->discard = AVDISCARD_ALL;
        }
    }
    AVStream* stream = format->streams[index];
    const AVCodecParameters* parameters = stream->codecpar;
    const AVCodecID codecId = parameters->codec_id;
    const bool isAac = codecId == AV_CODEC_ID_AAC || codecId == AV_CODEC_ID_AAC_LATM;

    packet = av_packet_alloc();
    frame = av_frame_alloc();
    if (!packet || !frame) {
        return finish(Outcome::OpenFailed);
    }
    if (!isAac) {
        const AVCodec* codec = avcodec_find_decoder(codecId);
        decoder = codec ? avcodec_alloc_context3(codec) : nullptr;
        if (!decoder || avcodec_parameters_to_context(decoder, parameters) < 0 ||
            avcodec_open2(decoder, codec, nullptr) < 0) {
            runtime_log::errorf("tuner : format non pris en charge : %s",
                                avcodec_get_name(codecId));
            return finish(Outcome::OpenFailed);
        }
    }

    StreamInfo info;
    info.codec = codecLabel(codecId);
    info.lossless = codecId == AV_CODEC_ID_FLAC;
    info.bitrate = parameters->bit_rate > 0 ? static_cast<int>(parameters->bit_rate / 1000)
                                            : station.bitrate;
    const std::string announced = upper(station.codec);
    AacProfile profile = announced == "AAC+" ? kHeAac : kAacLc;
    if (isAac && announced == "AAC+") {
        info.codec = "AAC+";
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!current(generation)) {
            return finish(Outcome::Aborted);
        }
        streaming_ = true;
        clearBuffer();
    }
    setState(generation, StreamState::Buffering);
    publishInfo(generation, info);

    Resampler resampler;
    std::vector<int16_t> converted;
    PcmBlock pcm;
    bool delivered = false;
    bool partial = false;
    int decodeErrors = 0;
    std::string title;
    Clock::time_point metadataAt{};
    Clock::time_point rateAt = Clock::now();
    int64_t rateBytes = 0;
    int64_t received = 0;

    const auto announceTitle = [&](const std::string& text) {
        if (!text.empty() && text != title && current(generation)) {
            title = text;
            if (callbacks_.title) {
                callbacks_.title(text);
            }
        }
    };
    // Métadonnées : paquets ICY, ou étiquettes des flux OGG, Opus et HLS
    const auto readMetadata = [&] {
        if (format->pb) {
            uint8_t* value = nullptr;
            if (av_opt_get(format->pb, "icy_metadata_packet", AV_OPT_SEARCH_CHILDREN, &value) >=
                    0 &&
                value) {
                announceTitle(icyStreamTitle(reinterpret_cast<const char*>(value)));
            }
            av_free(value);
        }
        const bool updated =
            (format->event_flags & AVFMT_EVENT_FLAG_METADATA_UPDATED) != 0 ||
            (stream->event_flags & AVSTREAM_EVENT_FLAG_METADATA_UPDATED) != 0 || !delivered;
        format->event_flags &= ~AVFMT_EVENT_FLAG_METADATA_UPDATED;
        stream->event_flags &= ~AVSTREAM_EVENT_FLAG_METADATA_UPDATED;
        if (!updated) {
            return;
        }
        for (AVDictionary* source : {stream->metadata, format->metadata}) {
            const auto tag = [&](const char* key) {
                const AVDictionaryEntry* entry = av_dict_get(source, key, nullptr, 0);
                return entry ? trim(toUtf8(entry->value)) : std::string();
            };
            const std::string direct = tag("StreamTitle");
            const std::string name = tag("title");
            const std::string artist = tag("artist");
            if (!direct.empty()) {
                announceTitle(direct);
                return;
            }
            // Un titre seul décrit souvent la station et non le morceau
            if (!name.empty() && !artist.empty()) {
                announceTitle(artist + " - " + name);
                return;
            }
        }
    };

    const auto deliver = [&]() -> bool {
        if (converted.empty()) {
            return true;
        }
        delivered = true;
        return push(generation, converted.data(), converted.size() / kOutputChannels);
    };

    while (current(generation) && !quit_) {
        interrupt.deadline = Clock::now() + timeout;
        const int read = av_read_frame(format, packet);
        if (read == AVERROR(EAGAIN)) {
            if (!sleepFor(generation, 0.01)) {
                break;
            }
            continue;
        }
        if (read < 0 && (!current(generation) || quit_)) {
            runtime_log::infof("tuner : lecture arrêtée (station changée ou arrêt demandé)");
            break;
        }
        if (read < 0) {
            char reason[AV_ERROR_MAX_STRING_SIZE] = {};
            av_strerror(read, reason, sizeof(reason));
            runtime_log::infof("tuner : lecture du flux terminée (%s, code %d%s), %lld octets reçus",
                               read == AVERROR_EOF ? "fin de flux" : reason, read,
                               Clock::now() > interrupt.deadline ? ", délai dépassé" : "",
                               static_cast<long long>(received));
            break;
        }
        if (packet->stream_index != index) {
            av_packet_unref(packet);
            continue;
        }
        received += packet->size;
        const Clock::time_point now = Clock::now();
        if (seconds(now - rateAt) >= 1.0) {
            const double kbps = (received - rateBytes) * 8.0 / 1000.0 / seconds(now - rateAt);
            rateAt = now;
            rateBytes = received;
            std::lock_guard<std::mutex> lock(mutex_);
            // Tampon plein : la réception suit forcément le débit du flux
            rateRatio_ = info.bitrate <= 0 || queued_ >= capacity_ * 3 / 4
                             ? 1.0
                             : std::min(1.0, kbps / info.bitrate);
        }
        if (metadataAt == Clock::time_point{} || seconds(now - metadataAt) >= 0.5) {
            metadataAt = now;
            readMetadata();
        }

        bool ok = true;
        if (isAac) {
            if (!aac) {
                AacConfig config;
                int rate = parameters->sample_rate > 0 ? parameters->sample_rate : 44100;
                int channels = parameters->ch_layout.nb_channels > 0
                                   ? parameters->ch_layout.nb_channels
                                   : 2;
                if (codecId == AV_CODEC_ID_AAC_LATM) {
                    config.framing = AacFraming::Latm;
                } else if (parseAdtsHeader(packet->data, static_cast<size_t>(packet->size),
                                           rate, channels)) {
                    config.framing = AacFraming::Adts;
                } else {
                    config.framing = AacFraming::Raw;
                }
                if (parameters->extradata_size > 0) {
                    config.extradata.assign(parameters->extradata,
                                            parameters->extradata + parameters->extradata_size);
                }
                config.sampleRate = rate;
                config.channels = channels;
                AacDecoderChain::Choice choice = aac_.open(config, profile);
                if (!choice.decoder) {
                    av_packet_unref(packet);
                    return finish(Outcome::NoDecoder);
                }
                aac = std::move(choice.decoder);
                partial = choice.partial;
                runtime_log::infof("tuner : décodeur AAC %s%s", aac->name().c_str(),
                                   partial ? " (AAC-LC seulement)" : "");
            }
            if (aac->decode(packet->data, static_cast<size_t>(packet->size), pcm)) {
                decodeErrors = 0;
                if (!pcm.samples.empty() && pcm.channels > 0) {
                    const uint8_t* plane = reinterpret_cast<const uint8_t*>(pcm.samples.data());
                    ok = resampler.convert(
                        &plane, static_cast<int>(pcm.samples.size() / pcm.channels),
                        AV_SAMPLE_FMT_FLT, pcm.sampleRate, pcm.channels, converted);
                    info.sampleRate = pcm.sampleRate;
                    info.channels = pcm.channels;
                    if (announced == "AAC+") {
                        info.codec = partial ? "AAC+ (LC)" : "AAC+";
                    }
                    publishInfo(generation, info);
                    ok = ok && deliver();
                }
            } else if (++decodeErrors >= kMaxDecodeErrors) {
                // Décodeur en panne : le suivant est essayé sans couper le flux
                runtime_log::warningf("tuner : décodeur AAC %s écarté", aac->name().c_str());
                aac_.exclude(aac->name());
                aac.reset();
                decodeErrors = 0;
            }
        } else {
            if (avcodec_send_packet(decoder, packet) >= 0) {
                while (ok && avcodec_receive_frame(decoder, frame) >= 0) {
                    ok = resampler.convert(frame->extended_data, frame->nb_samples,
                                           static_cast<AVSampleFormat>(frame->format),
                                           frame->sample_rate, frame->ch_layout.nb_channels,
                                           converted);
                    info.sampleRate = frame->sample_rate;
                    info.channels = frame->ch_layout.nb_channels;
                    publishInfo(generation, info);
                    ok = ok && deliver();
                }
                decodeErrors = 0;
            } else if (++decodeErrors > 50) {
                ok = false;
            }
        }
        av_packet_unref(packet);
        if (!ok) {
            if (current(generation) && !quit_) {
                runtime_log::warningf("tuner : lecture interrompue par la conversion audio ou le tampon (%s)",
                                      isAac ? "AAC" : "autre codec");
            } else {
                runtime_log::infof("tuner : lecture arrêtée (station changée ou arrêt demandé)");
            }
            break;
        }
    }
    return finish(delivered ? Outcome::Cut : Outcome::OpenFailed);
}

} // namespace webradio
