#include "audio_engine.h"

#include "core/equalizer.h"
#include "core/volume_law.h"
#include "src/runtime_log.h"
#include "usb/messages/messages.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace cdpusb {

namespace {

constexpr auto kIdlePeriod = std::chrono::milliseconds(3);
constexpr size_t kMinRingFrames = 8192;

} // namespace

AudioEngine::AudioEngine(std::unique_ptr<cdp::IPcmOutput> output,
                         std::unique_ptr<cdpaac::AacDecoderChain> aac, EngineOptions options)
    : output_(std::move(output)), aac_(std::move(aac)), options_(options) {
    volume_ = std::clamp(options_.volume, 0, 100);
    sourceIo_.policy = options_.io;
    sourceIo_.backend = options_.ioBackend;
    sourceIo_.cancel = ioCancel_;
    thread_ = std::thread(&AudioEngine::run, this);
}

AudioEngine::~AudioEngine() {
    ioCancel_->cancelled = true;     // une lecture en attente ne retarde pas la fermeture
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        quit_ = true;
    }
    wake_.notify_all();
    thread_.join();
    closeOutput();
}

// ------------------------------------------------------------------ fil audio
void AudioEngine::render(float* frames, size_t frameCount) noexcept {
    PcmRing& ring = *ring_;
    ring.applyDiscard();
    if (frameCount == 0) {
        return;   // rien à rendre : la place abandonnée est seulement reprise
    }
    size_t filled = 0;
    if (audible_.load(std::memory_order_acquire)) {
        filled = ring.read(frames, frameCount);
        if (filled == frameCount) {
            primed_.store(true, std::memory_order_relaxed);
        } else if (primed_.load(std::memory_order_relaxed) &&
                   !decodeDone_.load(std::memory_order_acquire)) {
            underruns_.fetch_add(1, std::memory_order_relaxed);
            primed_.store(false, std::memory_order_relaxed);
        }
    } else if (scrubbing_.load(std::memory_order_acquire) != 0) {
        scrubFrames_.fetch_add(frameCount, std::memory_order_relaxed);
    }
    std::fill(frames + filled * 2, frames + frameCount * 2, 0.0f);
    // Spectre : le son tel qu'il est décodé, avant le volume
    tap_.push(frames, frameCount);
    meter_.push(frames, frameCount);
    lastRenderNs_.store(std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count(),
                        std::memory_order_relaxed);

    // Egaliseur, après le spectre et avant le volume
    if (cdp::equalizerSettings(cdp::EqDevice::Usb).active()) {
        equalizer_.process(frames, filled, renderRate_.load(std::memory_order_relaxed));
    }
    // Volume avec une courte rampe, pour éviter les clics
    const float target = cdp::volumeGain(volume_.load(std::memory_order_relaxed),
                                         muted_.load(std::memory_order_relaxed));
    if (currentGain_ < 0) {
        currentGain_ = target;
    }
    const float step = static_cast<float>(
        1.0 / (kVolumeRampSeconds * renderRate_.load(std::memory_order_relaxed)));
    for (size_t i = 0; i < filled; ++i) {
        if (currentGain_ != target) {
            currentGain_ = currentGain_ < target ? std::min(target, currentGain_ + step)
                                                 : std::max(target, currentGain_ - step);
        }
        frames[i * 2] *= currentGain_;
        frames[i * 2 + 1] *= currentGain_;
    }
    if (filled == 0) {
        currentGain_ = target;
    }
    // Fondu d'entrée de la reprise : 0 puis 1 en 300 ms, sur le son effectivement rendu
    if (filled > 0) {
        uint32_t left = fadeLeft_.load(std::memory_order_acquire);
        const uint32_t total = fadeTotal_.load(std::memory_order_relaxed);
        if (left > 0 && total > 0) {
            for (size_t i = 0; i < filled && left > 0; ++i, --left) {
                const float factor = 1.0f - static_cast<float>(left) / static_cast<float>(total);
                frames[i * 2] *= factor;
                frames[i * 2 + 1] *= factor;
            }
            fadeLeft_.store(left, std::memory_order_release);
        }
    }
    mixClick(frames, frameCount, filled == 0, target);
}

// Salve brève d'une sinusoïde à décroissance rapide, comme un clic de connecteur
void AudioEngine::mixClick(float* frames, size_t frameCount, bool silent, float gain) noexcept {
    if (clickRequested_.exchange(false, std::memory_order_acq_rel) && silent) {
        clicking_ = true;
        clickFrame_ = 0;
    }
    if (!clicking_) {
        return;
    }
    if (!silent) {
        clicking_ = false;    // un son démarre : le clic est abandonné
        return;
    }
    constexpr double kFrequencyHz = 2400.0;
    constexpr double kDecayPerSecond = 160.0;
    constexpr double kLengthSeconds = 0.035;
    constexpr float kLevel = 0.28f;
    const double rate = renderRate_.load(std::memory_order_relaxed);
    const size_t length = static_cast<size_t>(kLengthSeconds * rate);
    for (size_t i = 0; i < frameCount && clickFrame_ < length; ++i, ++clickFrame_) {
        const double t = static_cast<double>(clickFrame_) / rate;
        const float sample = static_cast<float>(std::sin(6.283185307179586 * kFrequencyHz * t) *
                                                std::exp(-kDecayPerSecond * t)) *
                             kLevel * gain;
        frames[i * 2] += sample;
        frames[i * 2 + 1] += sample;
    }
    if (clickFrame_ >= length) {
        clicking_ = false;
    }
}

void AudioEngine::playClick() { clickRequested_.store(true, std::memory_order_release); }

// ------------------------------------------------------------------ commandes
void AudioEngine::post(std::function<void()> command) {
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        commands_.push_back(std::move(command));
        ++posted_;
    }
    wake_.notify_all();
}

bool AudioEngine::sync(int timeoutMs) {
    std::unique_lock<std::mutex> lock(commandMutex_);
    const uint64_t wanted = posted_;
    return done_.wait_for(lock, std::chrono::milliseconds(timeoutMs),
                          [&] { return executed_ >= wanted; });
}

void AudioEngine::play(std::vector<std::filesystem::path> queue, size_t index,
                       double seconds, bool fadeIn) {
    post([this, queue = std::move(queue), index, seconds, fadeIn]() mutable {
        queue_ = std::move(queue);
        nextSource_ = {};
        unreadable_ = 0;
        if (queue_.empty() || !openOutput()) {
            return;
        }
        state_ = EngineState::Playing;
        jumpTo(std::min(index, queue_.size() - 1), seconds, 1);
        if (fadeIn) {
            const uint32_t frames = static_cast<uint32_t>(
                kFadeInSeconds * renderRate_.load(std::memory_order_relaxed));
            fadeTotal_.store(frames, std::memory_order_relaxed);
            fadeLeft_.store(frames, std::memory_order_release);
        }
    });
}

void AudioEngine::pause() {
    post([this] {
        if (state_ == EngineState::Playing) {
            state_ = EngineState::Paused;
        }
    });
}

void AudioEngine::resume() {
    post([this] {
        if (queue_.empty() || state_ == EngineState::Playing || !openOutput()) {
            return;
        }
        const bool stopped = state_ == EngineState::Stopped;
        state_ = EngineState::Playing;
        if (stopped || markers_.empty()) {
            jumpTo(currentIndex_, stoppedAt_, 1);
        }
    });
}

void AudioEngine::stop() {
    post([this] {
        if (const Marker* marker = audible()) {
            currentIndex_ = marker->index;
        }
        state_ = EngineState::Stopped;
        stoppedAt_ = 0;
        flushBuffers();
    });
}

void AudioEngine::next() {
    post([this] {
        const Marker* marker = audible();
        const size_t from = marker ? marker->index : currentIndex_;
        size_t target = from + 1;
        if (target >= queue_.size()) {
            if (repeat_ != 2 || queue_.empty()) {
                return;
            }
            target = 0;                  // répétition de la portée : on reprend au début
        }
        if (state_ == EngineState::Stopped) {
            currentIndex_ = target;
            stoppedAt_ = 0;
        } else {
            jumpTo(target, 0, 1);
        }
    });
}

void AudioEngine::previous() {
    post([this] {
        if (queue_.empty()) {
            return;
        }
        const Marker* marker = audible();
        size_t index = marker ? marker->index : currentIndex_;
        if (audiblePosition() < kPreviousRestartSeconds && index > 0) {
            --index;
        }
        if (state_ == EngineState::Stopped) {
            currentIndex_ = index;
            stoppedAt_ = 0;
        } else {
            jumpTo(index, 0, -1);
        }
    });
}

void AudioEngine::seek(double seconds) {
    post([this, seconds] {
        const Marker* marker = audible();
        const size_t index = marker ? marker->index : currentIndex_;
        if (state_ == EngineState::Stopped) {
            stoppedAt_ = std::max(0.0, seconds);
        } else if (!queue_.empty()) {
            jumpTo(index, seconds, 1);
        }
    });
}

void AudioEngine::scrub(int direction) {
    post([this, direction] {
        const int wanted = direction > 0 ? 1 : direction < 0 ? -1 : 0;
        if (wanted == scrubDirection_ || state_ == EngineState::Stopped || !audible()) {
            return;
        }
        // Position atteinte jusqu'ici, bornée à la piste
        double position = audiblePosition();
        if (scrubDirection_ != 0) {
            position = scrubFrom_ + scrubDirection_ * kScrubSpeed *
                                        static_cast<double>(scrubFrames_.load()) /
                                        std::max(1u, outputRate_);
        }
        const double duration = audible()->info.duration;
        position = std::max(0.0, duration > 0 ? std::min(position, duration - 0.1) : position);
        scrubFrom_ = position;
        scrubFrames_ = 0;
        scrubDirection_ = wanted;
        scrubbing_ = wanted;
        if (wanted == 0) {
            jumpTo(audible()->index, position, 1);
        }
    });
}

void AudioEngine::setRepeat(int mode) {
    post([this, mode] {
        repeat_ = std::clamp(mode, 0, 2);
        nextSource_ = {};          // la piste préouverte peut ne plus être la bonne
        preopenFailed_ = 0;
    });
}

void AudioEngine::setShuffledTracks(bool shuffled) {
    post([this, shuffled] { options_.shuffledTracks = shuffled; });
}

void AudioEngine::replaceTail(size_t keepThrough, std::vector<std::filesystem::path> tail) {
    post([this, keepThrough, tail = std::move(tail)]() mutable {
        if (queue_.empty()) {
            return;
        }
        // La piste entendue est conservée avec ce qui la précède ; la suite est remplacée
        // sans la couper (EF-PLY-16)
        queue_.resize(std::min(keepThrough + 1, queue_.size()));
        queue_.insert(queue_.end(), std::make_move_iterator(tail.begin()),
                      std::make_move_iterator(tail.end()));
        nextSource_ = {};
        preopenFailed_ = 0;
        if (decodingIndex_ > keepThrough && state_ != EngineState::Stopped) {
            // La piste suivante était déjà décodée dans la file de son : on revient
            // à la piste entendue, à la position entendue
            jumpTo(keepThrough, audiblePosition(), 1);
        }
    });
}

void AudioEngine::setIoPolicy(const IoPolicy& policy) {
    post([this, policy] { sourceIo_.policy = policy; });
}

void AudioEngine::abortIo() {
    ioCancel_->cancelled = true;
    wake_.notify_all();
}

void AudioEngine::activate() {
    post([this] { openOutput(); });
}

void AudioEngine::setReplayGain(const ReplayGainSettings& settings) {
    // Le gain d'une piste est fixé à son ouverture : le changement vaut à la
    // frontière suivante
    post([this, settings] { options_.replayGain = settings; });
}

void AudioEngine::setVolume(int volume) {
    volume_ = std::clamp(volume, 0, 100);
    muted_ = false;
}

bool AudioEngine::release(int timeoutMs) {
    post([this] {
        if (const Marker* marker = audible()) {
            currentIndex_ = marker->index;
            stoppedAt_ = audiblePosition();
        }
        state_ = EngineState::Stopped;
        closeOutput();
    });
    return sync(timeoutMs);
}

// ------------------------------------------------------------------ sortie
bool AudioEngine::openOutput() {
    if (outputRate_ != 0) {
        return true;
    }
    // La file est prête avant que le fil audio ne démarre
    if (!ring_) {
        ring_ = std::make_unique<PcmRing>(static_cast<size_t>(
            std::max(0.2, options_.bufferSeconds) * cdp::kDefaultPcmRate));
    }
    ring_->reset();
    currentGain_ = -1.0f;
    std::string error;
    if (!output_->open(*this, error)) {
        emit({EngineEvent::Type::Failed, currentIndex_, OpenResult::Ok,
              message("erreur.sortie_audio") + " : " + error});
        state_ = EngineState::Stopped;
        return false;
    }
    outputRate_ = output_->sampleRate();
    renderRate_ = outputRate_;
    return true;
}

void AudioEngine::closeOutput() {
    audible_ = false;
    if (outputRate_ != 0) {
        output_->close();
        outputRate_ = 0;
    }
    // Plus aucun consommateur
    if (ring_) {
        ring_->reset();
    }
    markers_.clear();
    pending_.clear();
    pendingOffset_ = 0;
    resampler_.reset();
    source_.reset();
}

// Le périphérique a disparu ou changé : réouverture à la même position
void AudioEngine::reopenOutput() {
    const Marker* marker = audible();
    const size_t index = marker ? marker->index : currentIndex_;
    const double position = audiblePosition();
    const EngineState wanted = state_;
    runtime_log::warningf("[USB] sortie audio perdue : reouverture");
    closeOutput();
    if (!openOutput()) {
        state_ = EngineState::Paused;
        currentIndex_ = index;
        stoppedAt_ = position;
        return;
    }
    state_ = wanted;
    if (wanted != EngineState::Stopped) {
        jumpTo(index, position, 1);
    }
}

// ------------------------------------------------------------------ pistes
void AudioEngine::flushBuffers() {
    audible_ = false;
    if (ring_) {
        ring_->discard();
    }
    pending_.clear();
    pendingOffset_ = 0;
    resampler_.reset();
    markers_.clear();
    source_.reset();
    scrubDirection_ = 0;
    scrubbing_ = 0;
    allDecoded_ = false;
    finished_ = false;
    decodeDone_ = false;
    primed_ = false;
}

// Première piste lisible à partir de `from`, dans le sens `step`
bool AudioEngine::openSource(size_t from, int step, Opened& out) {
    for (size_t index = from; index < queue_.size();) {
        auto source = std::make_unique<TrackSource>();
        std::string error;
        const OpenResult result = source->open(queue_[index], *aac_, error, &sourceIo_);
        if (result == OpenResult::Ok) {
            unreadable_ = 0;
            out = {std::move(source), index};
            return true;
        }
        if (result == OpenResult::NetworkStalled) {
            // Pas une piste abîmée : pause, la lecture reprendra à cet endroit
            networkLost_ = true;
            state_ = EngineState::Paused;
            currentIndex_ = index;
            emit({EngineEvent::Type::NetworkLost, index, result, "RÉSEAU INDISPONIBLE"});
            return false;
        }
        if (result != OpenResult::NoAudio) {
            emit({EngineEvent::Type::TrackSkipped, index, result, error});
        }
        if (result == OpenResult::Unreadable && ++unreadable_ >= kMaxUnreadable) {
            state_ = EngineState::Stopped;
            emit({EngineEvent::Type::Failed, index, result, message("erreur.fichiers_illisibles")});
            return false;
        }
        if (step < 0 && index == 0) {
            step = 1;   // rien avant : on repart vers l'avant
        }
        index = step < 0 ? index - 1 : index + 1;
    }
    return false;
}

void AudioEngine::startTrack(Opened opened, double seconds) {
    source_ = std::move(opened.source);
    decodingIndex_ = opened.index;
    double start = 0;
    if (seconds > 0 && source_->seek(seconds)) {
        start = seconds;
    }
    decodedSeconds_ = start;
    gain_ = replayGainFor(source_->info().replayGain, options_.replayGain,
                          options_.shuffledTracks);
    // Le même rééchantillonneur sert si la fréquence est la même ; sinon la fin
    // de la piste précédente est d'abord rendue
    resampler_.configure(source_->info().sampleRate, static_cast<int>(outputRate_), pending_);
    Marker marker;
    marker.at = ring_->writtenFrames() + (pending_.size() - pendingOffset_) / 2 +
                resampler_.delayFrames();
    marker.index = opened.index;
    marker.startSeconds = start;
    marker.info = source_->info();
    markers_.push_back(std::move(marker));
    allDecoded_ = false;
    decodeDone_ = false;
}

bool AudioEngine::loadTrack(size_t index, double seconds, int step) {
    Opened opened;
    if (nextSource_.source && nextSource_.index == index) {
        opened = std::move(nextSource_);
        nextSource_ = {};
    } else if (!openSource(index, step, opened)) {
        return false;
    }
    if (opened.index != index) {
        seconds = 0;
    }
    startTrack(std::move(opened), seconds);
    return true;
}

void AudioEngine::jumpTo(size_t index, double seconds, int step) {
    flushBuffers();
    networkLost_ = false;
    preopenFailed_ = 0;
    // La piste déjà préouverte ne sert que si c'est celle demandée
    if (nextSource_.index != index) {
        nextSource_ = {};
    }
    currentIndex_ = index;
    stoppedAt_ = std::max(0.0, seconds);
    if (!loadTrack(index, seconds, step) && state_ != EngineState::Stopped && !networkLost_) {
        // Plus rien de lisible
        state_ = EngineState::Stopped;
        stoppedAt_ = 0;
        emit({EngineEvent::Type::Finished, index, OpenResult::Ok, {}});
    }
}

// Piste qui suit celle qu'on décode, selon la répétition ; kNone : fin de la file
size_t AudioEngine::followingIndex() const {
    if (queue_.empty()) {
        return kNone;
    }
    if (repeat_ == 1) {
        return decodingIndex_;
    }
    if (decodingIndex_ + 1 < queue_.size()) {
        return decodingIndex_ + 1;
    }
    return repeat_ == 2 ? 0 : kNone;
}

void AudioEngine::preopenNext() {
    const double duration = source_->info().duration;
    const size_t following = followingIndex();
    if (nextSource_.source || following == kNone || preopenFailed_ == following + 1 ||
        (duration > 0 && duration - decodedSeconds_ > options_.preopenSeconds)) {
        return;
    }
    // La seule piste suivante, sans rien signaler : un échec sera traité à la
    // frontière, sans interrompre la piste en cours
    auto source = std::make_unique<TrackSource>();
    std::string error;
    if (source->open(queue_[following], *aac_, error, &sourceIo_) == OpenResult::Ok) {
        nextSource_ = {std::move(source), following};
    } else {
        preopenFailed_ = following + 1;
    }
}

void AudioEngine::finishDecoding() {
    resampler_.flush(pending_);
    source_.reset();
    allDecoded_ = true;
}

// Fait avancer le décodage ; true : il reste de quoi faire tout de suite
bool AudioEngine::fill() {
    if (outputRate_ == 0 || state_ == EngineState::Stopped || scrubDirection_ != 0) {
        return false;
    }
    if (pendingOffset_ < pending_.size()) {
        const size_t written = ring_->write(pending_.data() + pendingOffset_,
                                            (pending_.size() - pendingOffset_) / 2);
        pendingOffset_ += written * 2;
        if (pendingOffset_ < pending_.size()) {
            return false;   // file pleine
        }
        pending_.clear();
        pendingOffset_ = 0;
    }
    if (allDecoded_) {
        decodeDone_ = true;
        return false;
    }
    if (!source_ || ring_->writable() < std::min(kMinRingFrames, ring_->capacity() / 4)) {
        return false;
    }
    if (ioCancel_->cancelled) {
        return false;      // arrêt demandé : la commande suivante s'en charge
    }
    std::vector<float> block;
    if (source_->read(block)) {
        const size_t frames = block.size() / 2;
        decodedSeconds_ += static_cast<double>(frames) / source_->info().sampleRate;
        // ReplayGain avant le volume, exactement à la frontière des pistes
        if (gain_.linear != 1.0f) {
            for (float& sample : block) {
                sample *= gain_.linear;
                if (gain_.limit) {
                    sample = std::clamp(sample, -1.0f, 1.0f);
                }
            }
        }
        resampler_.process(block.data(), frames, pending_);
        preopenNext();
        return state_ != EngineState::Stopped;
    }
    if (ioCancel_->cancelled) {
        return false;
    }
    if (source_->stalled()) {
        handleNetworkLoss();
        return false;
    }
    if (source_->failed()) {
        emit({EngineEvent::Type::TrackSkipped, decodingIndex_, OpenResult::Unreadable,
              "erreur en cours de lecture"});
    }
    const size_t following = followingIndex();
    if (following == kNone || !loadTrack(following, 0, 1)) {
        if (networkLost_) {
            // La piste suivante est sur un partage perdu : pause avant elle
            stoppedAt_ = 0;
            flushBuffers();
            return false;
        }
        if (state_ == EngineState::Stopped) {   // fichiers illisibles
            flushBuffers();
            return false;
        }
        finishDecoding();
    }
    return true;
}

// ------------------------------------------------------------------ position
uint64_t AudioEngine::playedFrames() const {
    if (!ring_ || outputRate_ == 0) {
        return 0;
    }
    const uint64_t read = ring_->readFrames();
    // Tant que la file se vide, la latence de la sortie n'est pas encore entendue
    const uint64_t latency =
        (allDecoded_ && ring_->buffered() == 0) ? 0 : output_->latencyFrames();
    return read > latency ? read - latency : 0;
}

const AudioEngine::Marker* AudioEngine::audible() const {
    if (markers_.empty()) {
        return nullptr;
    }
    const uint64_t played = playedFrames();
    const Marker* found = &markers_.front();
    for (const Marker& marker : markers_) {
        if (marker.at <= played) {
            found = &marker;
        }
    }
    return found;
}

double AudioEngine::audiblePosition() const {
    const Marker* marker = audible();
    if (!marker || outputRate_ == 0) {
        return stoppedAt_;
    }
    const uint64_t played = playedFrames();
    const double since =
        played > marker->at ? static_cast<double>(played - marker->at) / outputRate_ : 0.0;
    return marker->startSeconds + since;
}

void AudioEngine::updatePosition() {
    if (state_ == EngineState::Stopped || markers_.empty()) {
        return;
    }
    const uint64_t played = playedFrames();
    for (Marker& marker : markers_) {
        const bool first = &marker == &markers_.front();
        if (!marker.announced && (first || marker.at < played)) {
            marker.announced = true;
            currentIndex_ = marker.index;
            emit({EngineEvent::Type::TrackStarted, marker.index, OpenResult::Ok, {}});
        }
    }
    // Les pistes entièrement entendues sont oubliées
    while (markers_.size() > 1 && markers_[1].at < played) {
        markers_.pop_front();
    }
    if (allDecoded_ && !finished_ && pending_.empty() && ring_->buffered() == 0 &&
        state_ == EngineState::Playing) {
        finished_ = true;
        state_ = EngineState::Stopped;
        stoppedAt_ = 0;
        currentIndex_ = 0;   // arrêt au début de la file (EF-PLY-15)
        emit({EngineEvent::Type::Finished, decodingIndex_, OpenResult::Ok, {}});
        flushBuffers();
    }
}

// La lecture du fichier en cours ne revient plus : pause à la position entendue
void AudioEngine::handleNetworkLoss() {
    const Marker* marker = audible();
    const size_t index = marker ? marker->index : decodingIndex_;
    const double position = marker ? audiblePosition() : decodedSeconds_;
    networkLost_ = true;
    state_ = EngineState::Paused;
    currentIndex_ = index;
    stoppedAt_ = position;
    nextSource_ = {};
    flushBuffers();
    emit({EngineEvent::Type::NetworkLost, index, OpenResult::NetworkStalled, "RÉSEAU INDISPONIBLE"});
}

void AudioEngine::emit(EngineEvent event) {
    std::lock_guard<std::mutex> lock(statusMutex_);
    events_.push_back(std::move(event));
}

void AudioEngine::publish() {
    EngineStatus status;
    status.state = state_;
    const Marker* marker = state_ == EngineState::Stopped ? nullptr : audible();
    status.index = marker ? marker->index : currentIndex_;
    status.position = marker ? audiblePosition() : stoppedAt_;
    status.scrubbing = scrubDirection_ != 0;
    if (status.scrubbing && marker) {
        const double duration = marker->info.duration;
        double position = scrubFrom_ + scrubDirection_ * kScrubSpeed *
                                           static_cast<double>(scrubFrames_.load()) /
                                           std::max(1u, outputRate_);
        position = std::max(0.0, position);
        status.position = duration > 0 ? std::min(position, duration) : position;
    }
    if (marker) {
        status.info = marker->info;
    }
    status.outputRate = outputRate_;
    status.underruns = underruns_;
    std::lock_guard<std::mutex> lock(statusMutex_);
    if (status.underruns != status_.underruns) {
        runtime_log::warningf("[USB] tampon audio vide (%u)", status.underruns);
    }
    status_ = std::move(status);
}

std::array<double, 2> AudioEngine::levels() const {
    const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
    if (!audible_.load(std::memory_order_acquire) ||
        now - lastRenderNs_.load(std::memory_order_relaxed) > 150000000) {
        return {LevelMeter::kSilenceDb, LevelMeter::kSilenceDb};
    }
    return {meter_.dbfs(0), meter_.dbfs(1)};
}

std::vector<int> AudioEngine::spectrum(int bands, int rows) const {
    const int64_t now = std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch()).count();
    // Sortie fermée ou arrêtée : plus de rendu, donc plus de son
    if (!audible_.load(std::memory_order_acquire) ||
        now - lastRenderNs_.load(std::memory_order_relaxed) > 150000000) {
        return std::vector<int>(static_cast<size_t>(std::max(bands, 0)), 0);
    }
    float samples[kSpectrumPoints];
    tap_.latest(samples, kSpectrumPoints);
    return analyzeSpectrum(samples, renderRate_.load(std::memory_order_relaxed), bands, rows);
}

EngineStatus AudioEngine::status() const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    return status_;
}

std::vector<EngineEvent> AudioEngine::takeEvents() {
    std::lock_guard<std::mutex> lock(statusMutex_);
    std::vector<EngineEvent> out;
    out.swap(events_);
    return out;
}

size_t AudioEngine::renderableFrames(size_t block) const {
    if (!audible_ || !ring_) {
        return 0;
    }
    const bool done = decodeDone_;
    const size_t buffered = ring_->buffered();
    return buffered >= block ? block : done ? buffered : 0;
}

// ------------------------------------------------------------------ fil de décodage
void AudioEngine::run() {
    while (true) {
        std::function<void()> command;
        {
            std::lock_guard<std::mutex> lock(commandMutex_);
            if (quit_) {
                return;
            }
            if (!commands_.empty()) {
                command = std::move(commands_.front());
                commands_.pop_front();
            }
        }
        if (command) {
            ioCancel_->cancelled = false;    // une commande reprend la main (abortIo)
            command();
        }
        if (outputRate_ != 0 && output_->failed()) {
            reopenOutput();
        }
        const bool busy = fill();
        updatePosition();
        // Le son ne part qu'une fois la file amorcée, ou tout décodé
        const bool playing = state_ == EngineState::Playing && scrubDirection_ == 0 &&
                             ring_ && outputRate_ != 0;
        if (!playing) {
            audible_ = false;
        } else if (!audible_ && (allDecoded_ || !busy || ring_->buffered() >= kMinRingFrames)) {
            audible_ = true;
        }
        publish();
        std::unique_lock<std::mutex> lock(commandMutex_);
        if (command) {
            ++executed_;
            done_.notify_all();
        }
        if (!busy && commands_.empty() && !quit_) {
            wake_.wait_for(lock, kIdlePeriod);
        }
    }
}

} // namespace cdpusb
