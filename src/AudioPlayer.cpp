#include "AudioPlayer.hpp"
#include "Debug.hpp"
#include "SectorReadAhead.hpp"
#include "../core/spectrum_lcd_adapter.h"
#include <cstdio>
#include <cstdarg>
#include <chrono>
#include <memory>
#include <system_error>

AudioPlayer::AudioPlayer(CDDrive& drive, AudioOutput& output)
    : drive_(drive), output_(output), spectrum_adapter_(nullptr), playing_(false), paused_(false),
      stop_requested_(false), current_track_(1), resume_lsn_(0),
      resume_skip_frames_(0), verbose_(false) {
}

AudioPlayer::~AudioPlayer() {
    stop();
}

void AudioPlayer::logVerbose(const char* fmt, ...) {
    if (!verbose_) return;
    
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "[verbose] ");
    vfprintf(stderr, fmt, args);
    va_end(args);
}

bool AudioPlayer::play(int track) {
    if (playing_ || paused_) {
        return false;
    }
    
    if (track < 1 || track > drive_.getTrackCount()) {
        ERROR_PRINT("Invalid track number: %d\n", track);
        return false;
    }
    
    current_track_ = track;
    playing_ = true;
    stop_requested_ = false;
    resume_lsn_ = 0;
    resume_skip_frames_ = 0;
    
    if (output_.isInitialized()) {
        output_.prepare();
    }
    
    if (!startAudioThread()) {
        ERROR_PRINT("Failed to create audio thread\n");
        playing_ = false;
        return false;
    }
    
    return true;
}

void AudioPlayer::pause() {
    if (!playing_ || paused_) {
        return;
    }
    
    logVerbose("pause requested\n");
    paused_ = true;
    stop_requested_ = true;
    playing_ = false;
    
    joinAudioThread();
    
    stop_requested_ = false;
    
    if (output_.isInitialized()) {
        output_.stop();
        output_.prepare();
    }
}

void AudioPlayer::resume() {
    if (!paused_ || playing_) {
        return;
    }
    
    logVerbose("resume requested (resume_lsn=%ld)\n", (long)resume_lsn_.load());
    paused_ = false;
    stop_requested_ = false;
    playing_ = true;
    resume_skip_frames_ = 0;
    
    if (output_.isInitialized()) {
        output_.prepare();
    }
    
    if (!startAudioThread()) {
        ERROR_PRINT("Failed to create audio thread on resume\n");
        playing_ = false;
        paused_ = false;
        return;
    }
}

void AudioPlayer::stop() {
    stop_requested_ = true;
    playing_ = false;
    
    if (output_.isInitialized()) {
        output_.stop();
    }
    
    joinAudioThread();
    
    current_track_ = 1;
    resume_lsn_ = 0;
    resume_skip_frames_ = 0;
    paused_ = false;
}

bool AudioPlayer::nextTrack() {
    int track = current_track_;
    int track_count = drive_.getTrackCount();
    
    bool was_playing = playing_;
    
    if (was_playing) {
        stop_requested_ = true;
        joinAudioThread();
    }
    
    // Loop to first track if at last track
    if (track >= track_count) {
        current_track_ = 1;
    } else {
        current_track_ = track + 1;
    }
    
    if (was_playing) {
        stop_requested_ = false;
        playing_ = true;
        paused_ = false;
        resume_lsn_ = 0;
        resume_skip_frames_ = 0;
        
        if (output_.isInitialized()) {
            output_.prepare();
        }
        
        if (!startAudioThread()) {
            ERROR_PRINT("Failed to create audio thread\n");
            playing_ = false;
            return false;
        }
    }
    
    return true;
}

bool AudioPlayer::previousTrack() {
    int track = current_track_;
    int track_count = drive_.getTrackCount();
    
    bool was_playing = playing_;
    
    if (was_playing) {
        stop_requested_ = true;
        joinAudioThread();
    }
    
    // Loop to last track if at first track
    if (track <= 1) {
        current_track_ = track_count;
    } else {
        current_track_ = track - 1;
    }
    
    if (was_playing) {
        stop_requested_ = false;
        playing_ = true;
        paused_ = false;
        resume_lsn_ = 0;
        resume_skip_frames_ = 0;
        
        if (output_.isInitialized()) {
            output_.prepare();
        }
        
        if (!startAudioThread()) {
            ERROR_PRINT("Failed to create audio thread\n");
            playing_ = false;
            return false;
        }
    }
    
    return true;
}

bool AudioPlayer::startAudioThread() {
    // Un thread terminé de lui-même (fin de piste, erreur) reste à joindre
    joinAudioThread();
    try {
        audio_thread_ = std::thread(&AudioPlayer::audioThread, this);
    } catch (const std::system_error&) {
        return false;
    }
    return true;
}

void AudioPlayer::joinAudioThread() {
    if (audio_thread_.joinable()) {
        audio_thread_.join();
    }
}

void AudioPlayer::audioThread() {
    int track = current_track_;
    cdp_lsn_t first_lsn, last_lsn, current_lsn;
    int16_t buffer[kCdSectorBytes / sizeof(int16_t)];
    
    first_lsn = drive_.getTrackFirstSector(track);
    last_lsn = drive_.getTrackLastSector(track);
    
    if (first_lsn == -1 || last_lsn == -1) {
        ERROR_PRINT("Invalid track %d\n", track);
        return;
    }
    
    current_lsn = (resume_lsn_ > 0) ? resume_lsn_.load() : first_lsn;
    logVerbose("audio_thread: start_lsn=%ld (resume_lsn=%ld)\n", 
               (long)current_lsn, (long)resume_lsn_.load());
    
    resume_skip_frames_ = 0;
    
    // Le lecteur de CD n'est lu que par ce thread-là tant que l'objet existe
    std::unique_ptr<SectorReadAhead> reader;
    try {
        reader = std::make_unique<SectorReadAhead>(
            [this](void* data, cdp_lsn_t lsn, int count) {
                return drive_.readSector(data, lsn, count);
            },
            current_lsn, last_lsn);
    } catch (const std::system_error& e) {
        ERROR_PRINT("Failed to create read-ahead thread: %s\n", e.what());
        return;
    }

    bool completed_track = false;
    while (playing_ && !stop_requested_ && current_lsn <= last_lsn) {
        resume_lsn_ = current_lsn;
        
        if (paused_) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        
        if (!reader->pop(buffer, stop_requested_)) {
            if (reader->failed()) {
                ERROR_PRINT("Read error at LSN %ld\n", (long)reader->failedSector());
            }
            break;
        }
        
        if (output_.isInitialized()) {
            const int16_t* data_ptr = buffer;
            int frames_to_write = FRAMES_PER_SECTOR;
            
            if (resume_skip_frames_ > 0) {
                if (resume_skip_frames_ >= FRAMES_PER_SECTOR) {
                    resume_skip_frames_ = 0;
                    current_lsn++;
                    continue;
                }
                data_ptr = buffer + (resume_skip_frames_.load() * 2);
                frames_to_write = FRAMES_PER_SECTOR - resume_skip_frames_;
                resume_skip_frames_ = 0;
                logVerbose("resume: skipping %d frames\n", frames_to_write);
            }
            
            const long written = output_.write(data_ptr, static_cast<size_t>(frames_to_write));
            if (written < 0) {
                // If stop was requested, don't try to recover or log errors
                if (stop_requested_) {
                    logVerbose("Stop requested, exiting audio thread\n");
                    break;
                }
                if (!output_.recover(written)) {
                    // Double-check stop_requested_ before logging (another thread might have called stop)
                    if (!stop_requested_) {
                        ERROR_PRINT("Audio: write recovery failed: %s\n", output_.lastError().c_str());
                    }
                    break;
                }
                logVerbose("audio output recovered from error\n");
            } else if (written == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            } else if (spectrum_adapter_ && written > 0) {
                // Alimenter l'analyseur de spectre avec les données audio
                spectrum_adapter_->push_audio_samples(data_ptr, static_cast<size_t>(written));
            }
        } else {
            ERROR_PRINT("Audio output not initialized, playback stopped\n");
            break;
        }
        
        current_lsn++;
        
        if (stop_requested_) break;
    }

    if (!stop_requested_ && current_lsn > last_lsn) {
        completed_track = true;
    }
    
    logVerbose("audio_thread end: track=%d, stopped at LSN=%ld\n", track, (long)current_lsn);
    
    // Notify track end only after natural end of track.
    // Avoid auto-advancing on read/ALSA errors which can otherwise skip all tracks.
    if (completed_track && track_end_callback_) {
        track_end_callback_(track);
    }
}

int AudioPlayer::getCurrentTime() const {
    // CD audio: 44.1 kHz sample rate, 588 frames per sector
    // Time = LSN / 75 (CD sectors per second)
    cdp_lsn_t current_lsn = resume_lsn_.load();
    if (current_lsn == 0) {
        return 0;
    }
    // Get first sector of current track to calculate offset
    int track = current_track_;
    cdp_lsn_t first_lsn = drive_.getTrackFirstSector(track);
    if (first_lsn == -1) {
        return 0;
    }
    // Calculate elapsed sectors and convert to seconds (75 sectors/sec in CD audio)
    cdp_lsn_t elapsed_sectors = (current_lsn > first_lsn) ? (current_lsn - first_lsn) : 0;
    return static_cast<int>(elapsed_sectors / 75);
}

