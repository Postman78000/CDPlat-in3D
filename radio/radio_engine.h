#pragma once

// Moteur du tuner : annuaire et réseau sur un fil de travail, lecture par
// StreamPlayer. Les résultats sont des événements lus par la logique d'écran

#include "audio_sink.h"
#include "config.h"
#include "plugins/common/aac/decoder_help.h"
#include "radio_backend.h"
#include "station_directory.h"
#include "stream_player.h"
#include "core/level_meter.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

class SpectrumLCDAdapter;

namespace webradio {

class RadioEngine : public IRadioBackend {
public:
    struct Options {
        std::filesystem::path cacheDir;     // dossier « webradio » du cache
        std::filesystem::path dbFile;       // base SQLite ; vide : la base unique de l'utilisateur
        std::filesystem::path stateFile;    // ancien état JSON, importé une fois ; vide : cacheDir/etat.json
        EngineConfig config;
        InstallChoices choices;             // décodeurs AAC
        std::string decoderMessages;        // contenu de messages_decodeurs.json
        // Nuls : réseau et périphérique audio réels
        std::function<std::unique_ptr<IHttpClient>()> http;
        StationDirectory::Mirrors mirrors;
        std::unique_ptr<IAudioSink> sink;
        std::function<NetworkInfo()> network;
        int spectrumBands{20};
        int spectrumLevels{20};
    };

    explicit RadioEngine(Options options);
    ~RadioEngine() override;

    RadioState loadState() override;
    void saveState(const RadioState& state) override;
    void play(const Station& station) override;
    void pause() override;
    void stop() override;
    void setVolume(int volume) override;
    void setMuted(bool muted) override;
    void requestBand(const std::string& country) override;
    void requestCountries() override;
    void requestFullList(const std::string& country) override;
    void requestLogo(const Station& station) override;
    void requestThumbnail(const Station& station) override;
    std::vector<RadioEvent> takeEvents() override;
    StreamSnapshot snapshot() override;
    std::vector<int> spectrumLevels() override;
    std::array<double, 2> vuLevels() override;

    // Arrête la lecture et attend la libération de la sortie audio (bascule vers
    // le lecteur de CD). false : délai dépassé
    bool release(int timeoutMs = 3000);
    // PCM envoyé à la sortie, pour les VU-mètres
    void setPcmTap(std::function<void(const int16_t*, size_t)> tap);

private:
    void post(std::function<void()> job);
    void emit(RadioEvent event);
    void workLoop();

    Options options_;
    PresetStore store_;
    std::atomic<bool> quit_{false};
    std::unique_ptr<IHttpClient> http_;          // fil de travail
    std::unique_ptr<IHttpClient> streamHttp_;    // fil de réception
    std::unique_ptr<StationDirectory> directory_;
    std::unique_ptr<StationDirectory> streamDirectory_;
    std::unique_ptr<SpectrumLCDAdapter> spectrum_;
    std::unique_ptr<AacDecoderChain> aac_;
    std::unique_ptr<StreamPlayer> player_;
    std::atomic<bool> online_{true};
    LevelMeter meter_;

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::function<void()>> jobs_;
    std::vector<RadioEvent> events_;
    unsigned logoRequest_{0};
    std::function<void(const int16_t*, size_t)> pcmTap_;
    std::thread worker_;
};

} // namespace webradio
