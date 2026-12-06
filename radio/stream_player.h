#pragma once

// Lecture d'un flux : ouverture et découpage par FFmpeg, décodage,
// rééchantillonnage, tampon, reconnexion et métadonnées (§3.3, §3.4).
// Les commandes ne bloquent jamais : la réception et la sortie audio ont chacune
// leur fil. Les rappels arrivent de ces fils, sans verrou détenu

#include "audio_sink.h"
#include "config.h"
#include "aac.h"
#include "station.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace webradio {

enum class StreamState {
    Stopped,
    Connecting,
    Buffering,
    Live,
    Paused,
    Error,       // flux indisponible
    Offline,     // aucun réseau ; les tentatives continuent
    NoDecoder    // flux AAC sans décodeur AAC sur la machine
};
const char* streamStateName(StreamState state);
// Texte de la ligne 1 du LCD (§3.3)
const char* streamStateText(StreamState state);

struct StreamInfo {
    std::string codec;     // « MP3 », « AAC+ », « AAC+ (LC) », « FLAC »…
    int bitrate{0};        // kbit/s ; 0 : inconnu
    int sampleRate{0};     // 0 : pas encore connu
    int channels{0};
    bool lossless{false};

    bool operator==(const StreamInfo& o) const {
        return codec == o.codec && bitrate == o.bitrate && sampleRate == o.sampleRate &&
               channels == o.channels && lossless == o.lossless;
    }
};

struct StreamSnapshot {
    StreamState state{StreamState::Stopped};
    double bufferSeconds{0};
    int bufferPercent{0};      // par rapport à la capacité
    int underruns{0};          // sur les 60 dernières secondes
    double rateRatio{0};       // débit reçu / débit du flux
    double listenSeconds{0};   // temps en direct depuis le choix de la station
};

class StreamPlayer {
public:
    struct Options {
        double bufferStartS{1.0};
        double bufferCapacityS{8.0};
        std::vector<double> retryDelaysS{2, 5, 15, 30};
        // Une station jamais jointe : un premier échec, un dernier essai avec l'adresse à jour de
        // l'annuaire, puis « STATION INJOIGNABLE » (au plus ~2 x timeoutS, jamais bloqué sur
        // « CONNEXION »)
        int failuresBeforeRefresh{1};
        int timeoutS{10};          // ouverture et silence du réseau
        bool allowFiles{false};    // tests et diagnostic : fichiers locaux
    };

    struct Callbacks {
        std::function<void(StreamState)> state;
        std::function<void(const std::string&)> title;   // brut (StreamTitle)
        std::function<void(const StreamInfo&)> info;
        // Aucun décodeur AAC disponible (§3.14)
        std::function<void()> decoderMissing;
        // Adresse à jour d'une station (annuaire) ; true si trouvée
        std::function<bool(const std::string& uuid, Station& out)> refresh;
        // Contenu d'une liste .pls ou .m3u
        std::function<bool(const std::string& url, std::string& content)> fetch;
        std::function<bool()> online;
        // PCM réellement envoyé à la sortie, volume appliqué
        std::function<void(const int16_t* frames, size_t count)> pcm;
    };

    StreamPlayer(IAudioSink& sink, AacDecoderChain& aac, const Options& options,
                 Callbacks callbacks);
    ~StreamPlayer();
    StreamPlayer(const StreamPlayer&) = delete;
    StreamPlayer& operator=(const StreamPlayer&) = delete;

    // Se connecte à la station ; une station différente remet à zéro la durée
    // d'écoute
    void play(const Station& station);
    // Coupe le son et la réception : la reprise repart en direct
    void pause();
    void stop();

    void setVolume(int volume);   // 0 à 100
    void setMuted(bool muted);

    StreamSnapshot snapshot() const;
    // Attend la fin du travail en cours et la fermeture de la sortie audio
    // (bascule vers l'autre appareil). false : délai dépassé
    bool waitReleased(int timeoutMs);

    // Gain appliqué au PCM : courbe quadratique (v/100)², 0 = silence, 100 = gain 1
    static float gainFor(int volume, bool muted);

private:
    enum class Outcome { Aborted, OpenFailed, Cut, NoDecoder };
    struct Session;
    using Clock = std::chrono::steady_clock;

    void receiveLoop();
    void outputLoop();
    void runStation(unsigned generation, Station station);
    Outcome runStream(unsigned generation, const Station& station);
    bool current(unsigned generation) const { return generation_.load() == generation; }
    // Sans effet si la session est dépassée
    void setState(unsigned generation, StreamState state);
    void publishInfo(unsigned generation, const StreamInfo& info);
    // Ajoute au tampon en attendant de la place ; false : session dépassée
    bool push(unsigned generation, const int16_t* frames, size_t count);
    bool sleepFor(unsigned generation, double seconds);
    void clearBuffer();   // verrou détenu
    void command(bool play, StreamState state);
    int underrunsLocked(Clock::time_point now) const;

    IAudioSink& sink_;
    AacDecoderChain& aac_;
    Options options_;
    Callbacks callbacks_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic<unsigned> generation_{0};
    std::atomic<bool> quit_{false};
    bool wantPlay_{false};
    Station station_;

    StreamState state_{StreamState::Stopped};
    StreamInfo info_;
    std::vector<int16_t> ring_;   // entrelacé
    size_t capacity_{0};          // en trames
    size_t readIndex_{0};
    size_t queued_{0};
    bool streaming_{false};       // la réception alimente le tampon
    mutable std::deque<Clock::time_point> underruns_;
    double rateRatio_{0};
    double listened_{0};
    Clock::time_point liveSince_{};
    int volume_{42};
    bool muted_{false};
    bool receiveIdle_{true};
    bool sinkOpen_{false};

    std::thread receiveThread_;
    std::thread outputThread_;
};

} // namespace webradio
