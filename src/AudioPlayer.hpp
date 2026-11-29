#ifndef AUDIO_PLAYER_HPP
#define AUDIO_PLAYER_HPP

#include "CDDrive.hpp"
#include "AudioOutput.hpp"
#include <pthread.h>
#include <atomic>
#include <functional>
#include <memory>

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
    
    bool isPlaying() const { return playing_; }
    bool isPaused() const { return paused_; }
    int getCurrentTrack() const { return current_track_; }
    int getCurrentTime() const;  // Get elapsed time in seconds
    void setVerbose(bool verbose) { verbose_ = verbose; }
    
    // Callback when track finishes
    void setTrackEndCallback(std::function<void(int)> callback) { track_end_callback_ = callback; }
    
    // Spectrum analyzer (optional, for LCD equalizer display)
    void setSpectrumAdapter(SpectrumLCDAdapter* adapter) { spectrum_adapter_ = adapter; }

private:
    static void* audioThreadFunc(void* arg);
    void audioThread();
    void logVerbose(const char* fmt, ...);

    CDDrive& drive_;
    AudioOutput& output_;
    
    SpectrumLCDAdapter* spectrum_adapter_;
    
    std::atomic<bool> playing_;
    std::atomic<bool> paused_;
    std::atomic<bool> stop_requested_;
    std::atomic<int> current_track_;
    std::atomic<lsn_t> resume_lsn_;
    std::atomic<int> resume_skip_frames_;
    
    pthread_t audio_tid_;
    bool verbose_;
    std::function<void(int)> track_end_callback_;
    
    static constexpr int BUFFER_SIZE = 4096;
    static constexpr int FRAMES_PER_SECTOR = CDIO_CD_FRAMESIZE_RAW / 4; // 588 frames
};

#endif // AUDIO_PLAYER_HPP
