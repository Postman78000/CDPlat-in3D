#pragma once

// Moteur audio du lecteur USB : file de pistes, enchaînement sans blanc,
// ReplayGain, déplacements et volume. Les commandes sont exécutées par le fil de
// décodage ; le fil audio ne lit que la file de son

#include "pcm_ring.h"
#include "replay_gain.h"
#include "resampler.h"
#include "spectrum.h"
#include "track_source.h"

#include "core/equalizer.h"
#include "core/level_meter.h"

#include <array>
#include "core/pcm_output.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdpusb {

enum class EngineState { Stopped, Playing, Paused };

struct EngineEvent {
    enum class Type {
        TrackStarted,      // la piste `index` commence à s'entendre
        TrackSkipped,      // piste `index` sautée : `reason`
        Finished,          // fin de la file
        Failed,            // lecture arrêtée : `message`
        NetworkLost,       // la lecture réseau ne revient pas : pause, « RÉSEAU INDISPONIBLE »
    };
    Type type{Type::Finished};
    size_t index{0};
    OpenResult reason{OpenResult::Ok};
    std::string message;
};

struct EngineStatus {
    EngineState state{EngineState::Stopped};
    size_t index{0};            // piste entendue
    double position{0};         // secondes, sur le son réellement joué
    TrackInfo info;
    bool scrubbing{false};
    unsigned outputRate{0};     // 0 : sortie fermée
    unsigned underruns{0};      // ENF-06
};

struct EngineOptions {
    ReplayGainSettings replayGain;
    bool shuffledTracks{false};   // pour le ReplayGain Auto
    double bufferSeconds{2.0};
    double preopenSeconds{10.0};  // ouverture anticipée de la piste suivante
    int volume{50};
    IoPolicy io{IoPolicy::local()};   // lecture par le fil d'E/S ; réseau : IoPolicy::network()
    SourceIo::BackendFactory ioBackend;   // tests : lecture de fichier remplacée
};

class AudioEngine : private cdp::IPcmSource {
public:
    // `output` n'est ouverte qu'à la lecture ou par activate()
    AudioEngine(std::unique_ptr<cdp::IPcmOutput> output,
                std::unique_ptr<cdpaac::AacDecoderChain> aac, EngineOptions options = {});
    ~AudioEngine() override;
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // ------------------------------------------------ commandes (sans attente)
    // `fadeIn` : fondu d'entrée de 300 ms (reprise de lecture, EF-PLY-13)
    void play(std::vector<std::filesystem::path> queue, size_t index = 0, double seconds = 0,
              bool fadeIn = false);
    void pause();
    void resume();        // reprend, ou relance la piste après un arrêt
    void stop();          // revient au début de la piste (EF-PLY-15)
    void next();
    void previous();      // début de la piste après 3 s, sinon la précédente
    void seek(double seconds);
    // Avance (+1) ou retour (-1) rapide à ×8, son coupé ; 0 : fin (EF-PLY-04)
    void scrub(int direction);
    void activate();      // ouvre la sortie (mise en marche)
    // Répétition sans coupure : 0 arrêtée, 1 la piste, 2 la file (EF-PLY-05)
    void setRepeat(int mode);
    // Lecture en aléatoire par pistes : le ReplayGain automatique suit
    void setShuffledTracks(bool shuffled);
    // Remplace la suite de la file après la piste d'indice `keepThrough` sans couper la
    // piste en cours : changement de mode en cours de lecture (EF-PLY-16)
    void replaceTail(size_t keepThrough, std::vector<std::filesystem::path> tail);
    // Règles de lecture des fichiers des pistes ouvertes ensuite (clé locale ou réseau)
    void setIoPolicy(const IoPolicy& policy);
    // Retrait de clé, fermeture : interrompt tout de suite les lectures en attente, depuis
    // n'importe quel fil. À faire suivre de stop(), release() ou play(), qui rendent
    // le moteur de nouveau disponible (EF-SRC-04)
    void abortIo();
    void setReplayGain(const ReplayGainSettings& settings);

    // « Clic » d'interface synthétisé (insertion de la clé, EF-ANI-03), mélangé à la sortie
    // ouverte. Ignoré si un son est en cours de lecture. Appelable depuis tout fil
    void playClick();

    // Volume 0 à 100, appliqué à la sortie : effet immédiat
    void setVolume(int volume);
    void setMuted(bool muted) { muted_ = muted; }
    int volume() const { return volume_; }

    // ------------------------------------------------ avec attente
    // Libère la sortie (EF-FMT-10). false : pas libérée dans le délai
    bool release(int timeoutMs);
    // Attend que les commandes déjà données soient exécutées
    bool sync(int timeoutMs);

    // Spectre du son entendu (avant volume) : `bands` niveaux de 0 à `rows` ; des zéros si rien
    // ne se joue. Appelable depuis tout fil, sans verrou
    std::vector<int> spectrum(int bands, int rows) const;
    // Niveaux gauche et droit avant volume, en dBFS ; silence si rien ne se joue
    std::array<double, 2> levels() const;

    EngineStatus status() const;
    std::vector<EngineEvent> takeEvents();
    // Sorties pilotées par l'appelant (fichier et tests) : trames à demander
    // maintenant sans insérer de silence, au plus `block` ; 0 : attendre
    size_t renderableFrames(size_t block) const;

    static constexpr double kPreviousRestartSeconds = 3.0;
    static constexpr int kScrubSpeed = 8;
    static constexpr int kMaxUnreadable = 5;
    static constexpr double kVolumeRampSeconds = 0.02;
    static constexpr double kFadeInSeconds = 0.3;

private:
    // Début d'une piste dans la suite des trames données à la sortie
    struct Marker {
        uint64_t at{0};
        size_t index{0};
        double startSeconds{0};
        TrackInfo info;
        bool announced{false};
    };
    struct Opened {
        std::unique_ptr<TrackSource> source;
        size_t index{0};
    };

    void render(float* frames, size_t frameCount) noexcept override;
    void mixClick(float* frames, size_t frameCount, bool silent, float gain) noexcept;

    void post(std::function<void()> command);
    void run();
    void publish();

    // Tout ce qui suit n'est appelé que par le fil de décodage
    bool openOutput();
    void closeOutput();
    void reopenOutput();
    void flushBuffers();
    bool openSource(size_t from, int step, Opened& out);
    bool loadTrack(size_t index, double seconds, int step);
    void startTrack(Opened opened, double seconds);
    void preopenNext();
    bool fill();
    void finishDecoding();
    void jumpTo(size_t index, double seconds, int step);
    uint64_t playedFrames() const;
    const Marker* audible() const;
    double audiblePosition() const;
    void updatePosition();
    void emit(EngineEvent event);
    void handleNetworkLoss();
    size_t followingIndex() const;

    std::unique_ptr<cdp::IPcmOutput> output_;
    std::unique_ptr<cdpaac::AacDecoderChain> aac_;
    EngineOptions options_;
    std::unique_ptr<PcmRing> ring_;
    Resampler resampler_;

    // Fil de décodage
    std::vector<std::filesystem::path> queue_;
    std::unique_ptr<TrackSource> source_;
    SourceIo sourceIo_;
    std::shared_ptr<IoCancel> ioCancel_{std::make_shared<IoCancel>()};
    bool networkLost_{false};
    int repeat_{0};
    static constexpr size_t kNone = static_cast<size_t>(-1);
    Opened nextSource_;
    size_t preopenFailed_{0};      // 0 : aucun échec (la piste 0 n'est pas préouverte)
    size_t decodingIndex_{0};
    double decodedSeconds_{0};
    AppliedGain gain_;
    std::vector<float> pending_;
    size_t pendingOffset_{0};
    std::deque<Marker> markers_;
    EngineState state_{EngineState::Stopped};
    unsigned outputRate_{0};
    size_t currentIndex_{0};
    double stoppedAt_{0};
    int unreadable_{0};
    bool allDecoded_{false};
    bool finished_{false};
    double scrubFrom_{0};
    int scrubDirection_{0};

    // Partagé avec le fil audio
    std::atomic<bool> audible_{false};     // le fil audio doit rendre le son
    std::atomic<bool> decodeDone_{false};
    std::atomic<bool> primed_{false};
    std::atomic<int> volume_{80};
    std::atomic<bool> muted_{false};
    std::atomic<unsigned> renderRate_{cdp::kDefaultPcmRate};
    std::atomic<unsigned> underruns_{0};
    SpectrumTap tap_;
    LevelMeter meter_;
    std::atomic<int64_t> lastRenderNs_{0};
    std::atomic<uint64_t> scrubFrames_{0};
    std::atomic<int> scrubbing_{0};
    float currentGain_{-1.0f};             // fil audio seul
    cdp::Equalizer equalizer_{cdp::equalizerSettings(cdp::EqDevice::Usb)};   // fil audio seul
    std::atomic<uint32_t> fadeTotal_{0};   // fondu d'entrée : trames au total et restantes
    std::atomic<uint32_t> fadeLeft_{0};
    std::atomic<bool> clickRequested_{false};
    size_t clickFrame_{0};                 // fil audio seul
    bool clicking_{false};                 // fil audio seul

    // Partagé avec l'appelant
    mutable std::mutex statusMutex_;
    EngineStatus status_;
    std::vector<EngineEvent> events_;

    std::mutex commandMutex_;
    std::condition_variable wake_;
    std::condition_variable done_;
    std::deque<std::function<void()>> commands_;
    uint64_t posted_{0};
    uint64_t executed_{0};
    bool quit_{false};
    std::thread thread_;
};

} // namespace cdpusb
