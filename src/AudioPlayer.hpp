#ifndef AUDIO_PLAYER_HPP
#define AUDIO_PLAYER_HPP

#include "CDDrive.hpp"
#include "AudioOutput.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <thread>

// Forward declaration
class SpectrumLCDAdapter;

class AudioPlayer {
public:
    AudioPlayer(CDDrive& drive, AudioOutput& output);
    ~AudioPlayer();

    bool play(int track);
    void pause();
    void resume();
    void stop();
    bool nextTrack();
    bool previousTrack();
    // En lecture, la plage démarre aussitôt ; sinon elle attend la demande de lecture
    bool goToTrack(int track) { return changeTrack(track); }
    
    bool isPlaying() const { return playing_; }
    bool isPaused() const { return paused_; }
    int getCurrentTrack() const { return current_track_; }
    int getCurrentTime() const;  // Get elapsed time in seconds
    void setVerbose(bool verbose) { verbose_ = verbose; }
    
    // Callback when track finishes
    void setTrackEndCallback(std::function<void(int)> callback) { track_end_callback_ = callback; }
    
    // Spectrum analyzer (optional, for LCD equalizer display)
    void setSpectrumAdapter(SpectrumLCDAdapter* adapter) { spectrum_adapter_ = adapter; }

    // Volume (0 a 100) et muet. A 100 sans muet, les echantillons passent
    // inchanges ; sinon le gain est applique a une copie, avec une rampe d'un
    // secteur (13 ms) pour eviter les claquements. Le spectre reste avant gain.
    void setVolume(int volume);
    void setMuted(bool muted);
    int volume() const { return volume_; }
    bool muted() const { return muted_; }

private:
    bool changeTrack(int track);
    bool startAudioThread();
    void joinAudioThread();
    void audioThread();
    void logVerbose(const char* fmt, ...);

    CDDrive& drive_;
    AudioOutput& output_;
    
    SpectrumLCDAdapter* spectrum_adapter_;
    
    std::atomic<bool> playing_;
    std::atomic<bool> paused_;
    std::atomic<bool> stop_requested_;
    std::atomic<int> current_track_;
    std::atomic<cdp_lsn_t> resume_lsn_;
    std::atomic<int> resume_skip_frames_;
    std::atomic<int> volume_{100};
    std::atomic<bool> muted_{false};
    std::atomic<float> target_gain_{1.0f};
    
    std::thread audio_thread_;
    bool verbose_;
    std::function<void(int)> track_end_callback_;
    
    static constexpr int FRAMES_PER_SECTOR = kCdSectorBytes / 4; // 588 frames
};

#endif // AUDIO_PLAYER_HPP
