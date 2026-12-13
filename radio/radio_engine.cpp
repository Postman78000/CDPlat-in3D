#include "radio_engine.h"

#include "files.h"
#include "logo.h"
#include "src/runtime_log.h"
#include "core/spectrum_lcd_adapter.h"

#include <chrono>

namespace webradio {

namespace {
constexpr auto kNetworkInterval = std::chrono::seconds(3);
}

RadioEngine::RadioEngine(Options options)
    : options_(std::move(options)),
      store_(options_.dbFile, options_.stateFile.empty() ? options_.cacheDir / "etat.json" : options_.stateFile) {
    if (!options_.http) {
        options_.http = [this] { return makeCurlClient(&quit_); };
    }
    if (!options_.network) {
        options_.network = [] { return queryNetwork(); };
    }
    if (!options_.sink) {
        options_.sink = makeDeviceSink();
    }
    http_ = options_.http();
    streamHttp_ = options_.http();
    directory_ = std::make_unique<StationDirectory>(*http_, options_.cacheDir, options_.config,
                                                    options_.mirrors);
    streamDirectory_ = std::make_unique<StationDirectory>(*streamHttp_, options_.cacheDir,
                                                          options_.config, options_.mirrors);
    spectrum_ = std::make_unique<SpectrumLCDAdapter>(
        static_cast<size_t>(options_.spectrumBands), false, 3, options_.spectrumLevels);
    spectrum_->start();
    aac_ = std::make_unique<AacDecoderChain>(AacDecoderChain::system(
        options_.choices.aacDecoders, {options_.choices.ffmpegAacDir}));

    StreamPlayer::Callbacks callbacks;
    callbacks.state = [this](StreamState state) {
        RadioEvent event;
        event.type = RadioEvent::Type::StreamState;
        event.state = state;
        emit(std::move(event));
    };
    callbacks.info = [this](const StreamInfo& info) {
        RadioEvent event;
        event.type = RadioEvent::Type::StreamInfo;
        event.info = info;
        emit(std::move(event));
    };
    callbacks.title = [this](const std::string& title) {
        RadioEvent event;
        event.type = RadioEvent::Type::Title;
        event.text = title;
        emit(std::move(event));
    };
    callbacks.decoderMissing = [this] {
        RadioEvent event;
        event.type = RadioEvent::Type::DecoderMissing;
        event.lines = cdpaac::decoderHelp(cdpaac::detectSystem(), options_.decoderMessages);
        for (const AacDecoderChain::Report& report : aac_->report()) {
            runtime_log::warningf("tuner : décodeur AAC %s indisponible (%s)",
                                  report.name.c_str(), report.probe.detail.c_str());
        }
        emit(std::move(event));
    };
    callbacks.refresh = [this](const std::string& uuid, Station& out) {
        std::string error;
        return streamDirectory_->refresh(uuid, out, error);
    };
    callbacks.fetch = [this](const std::string& url, std::string& content) {
        std::string error;
        return streamHttp_->get(url, content, error, 10, 64 * 1024);
    };
    callbacks.online = [this] { return online_.load(); };
    callbacks.pcm = [this](const int16_t* frames, size_t count) {
        spectrum_->push_audio_samples(frames, count);
        meter_.push(frames, count);
        std::lock_guard<std::mutex> lock(mutex_);
        if (pcmTap_) {
            pcmTap_(frames, count);
        }
    };

    StreamPlayer::Options playerOptions;
    playerOptions.bufferStartS = options_.config.bufferStartS;
    playerOptions.bufferCapacityS = options_.config.bufferCapacityS;
    player_ = std::make_unique<StreamPlayer>(*options_.sink, *aac_, playerOptions,
                                             std::move(callbacks));
    worker_ = std::thread([this] { workLoop(); });
}

RadioEngine::~RadioEngine() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;   // interrompt aussi la requête en cours
    }
    wake_.notify_all();
    worker_.join();
    player_.reset();
    spectrum_->stop();
}

void RadioEngine::post(std::function<void()> job) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs_.push_back(std::move(job));
    }
    wake_.notify_all();
}

void RadioEngine::emit(RadioEvent event) {
    std::lock_guard<std::mutex> lock(mutex_);
    events_.push_back(std::move(event));
}

void RadioEngine::workLoop() {
    auto nextNetwork = std::chrono::steady_clock::now();
    NetworkInfo last;
    bool first = true;
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_until(lock, nextNetwork,
                             [this] { return quit_.load() || !jobs_.empty(); });
            if (quit_) {
                return;
            }
            if (!jobs_.empty()) {
                job = std::move(jobs_.front());
                jobs_.pop_front();
            }
        }
        if (job) {
            job();
        }
        if (std::chrono::steady_clock::now() >= nextNetwork) {
            nextNetwork = std::chrono::steady_clock::now() + kNetworkInterval;
            const NetworkInfo info = options_.network();
            online_ = info.online();
            if (first || info.type != last.type || info.wifiPercent != last.wifiPercent) {
                first = false;
                last = info;
                RadioEvent event;
                event.type = RadioEvent::Type::Network;
                event.network = info;
                emit(std::move(event));
            }
        }
    }
}

RadioState RadioEngine::loadState() {
    std::string warning;
    RadioState state = store_.load(warning);
    if (!warning.empty()) {
        runtime_log::warningf("%s", warning.c_str());
    }
    return state;
}

void RadioEngine::saveState(const RadioState& state) {
    if (!store_.save(state)) {
        runtime_log::errorf("tuner : état non enregistré");
    }
}

void RadioEngine::play(const Station& station) {
    player_->play(station);
    if (options_.config.countClicks) {
        post([this, uuid = station.uuid] { directory_->countClick(uuid); });
    }
}

void RadioEngine::pause() { player_->pause(); }
void RadioEngine::stop() { player_->stop(); }
void RadioEngine::setVolume(int volume) { player_->setVolume(volume); }
void RadioEngine::setMuted(bool muted) { player_->setMuted(muted); }

void RadioEngine::requestBand(const std::string& country) {
    post([this, country] {
        RadioEvent event;
        event.type = RadioEvent::Type::BandLoaded;
        std::string error;
        event.source = directory_->band(country, event.band, error);
        if (event.source == Source::None) {
            runtime_log::warningf("tuner : bande %s indisponible : %s", country.c_str(),
                                  error.c_str());
        }
        emit(std::move(event));
    });
}

void RadioEngine::requestFullList(const std::string& country) {
    post([this, country] {
        RadioEvent event;
        event.type = RadioEvent::Type::FullListLoaded;
        event.band.country = country;
        std::string error;
        event.source = directory_->fullList(country, event.band.stations, error);
        if (event.source == Source::None) {
            runtime_log::warningf("tuner : liste complète de %s indisponible : %s", country.c_str(),
                                  error.c_str());
        }
        emit(std::move(event));
    });
}

void RadioEngine::requestCountries() {
    post([this] {
        RadioEvent event;
        event.type = RadioEvent::Type::CountriesLoaded;
        std::string error;
        event.source = directory_->countries(event.countries, error);
        emit(std::move(event));
    });
}

void RadioEngine::requestLogo(const Station& station) {
    unsigned request = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        request = ++logoRequest_;
    }
    post([this, station, request] {
        {
            // Seul le logo de la dernière station choisie est téléchargé
            std::lock_guard<std::mutex> lock(mutex_);
            if (request != logoRequest_) {
                return;
            }
        }
        RadioEvent event;
        event.type = RadioEvent::Type::LogoLoaded;
        event.text = station.uuid;
        event.data = loadLogo(station, options_.cacheDir / "logos", *http_);
        emit(std::move(event));
    });
}

void RadioEngine::requestThumbnail(const Station& station) {
    post([this, station] {
        RadioEvent event;
        event.type = RadioEvent::Type::LogoLoaded;
        event.text = station.uuid;
        event.data = loadLogo(station, options_.cacheDir / "logos", *http_);
        emit(std::move(event));
    });
}

std::vector<RadioEvent> RadioEngine::takeEvents() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<RadioEvent> out;
    out.swap(events_);
    return out;
}

StreamSnapshot RadioEngine::snapshot() { return player_->snapshot(); }

std::vector<int> RadioEngine::spectrumLevels() {
    if (player_->snapshot().state != StreamState::Live) {
        return std::vector<int>(static_cast<size_t>(options_.spectrumBands), 0);
    }
    return spectrum_->getLevels();
}

std::array<double, 2> RadioEngine::vuLevels() {
    if (player_->snapshot().state != StreamState::Live) {
        return {LevelMeter::kSilenceDb, LevelMeter::kSilenceDb};
    }
    const double reference = options_.config.vuReferenceDbfs;
    return {meter_.dbfs(0) - reference, meter_.dbfs(1) - reference};
}

bool RadioEngine::release(int timeoutMs) {
    player_->stop();
    return player_->waitReleased(timeoutMs);
}

void RadioEngine::setPcmTap(std::function<void(const int16_t*, size_t)> tap) {
    std::lock_guard<std::mutex> lock(mutex_);
    pcmTap_ = std::move(tap);
}

} // namespace webradio
