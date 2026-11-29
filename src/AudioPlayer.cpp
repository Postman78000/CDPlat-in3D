#include "AudioPlayer.hpp"
#include "Debug.hpp"
#include "../core/spectrum_lcd_adapter.h"
#include <cstdio>
#include <cstdarg>
#include <unistd.h>

AudioPlayer::AudioPlayer(CDDrive& drive, AudioOutput& output)
    : drive_(drive), output_(output), spectrum_adapter_(nullptr), playing_(false), paused_(false),
      stop_requested_(false), current_track_(1), resume_lsn_(0),
      resume_skip_frames_(0), audio_tid_(0), verbose_(false) {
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
    
    if (pthread_create(&audio_tid_, nullptr, audioThreadFunc, this) != 0) {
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
    
    if (audio_tid_) {
        pthread_join(audio_tid_, nullptr);
        audio_tid_ = 0;
    }
    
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
    
    if (pthread_create(&audio_tid_, nullptr, audioThreadFunc, this) != 0) {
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
    
    if (audio_tid_) {
        pthread_join(audio_tid_, nullptr);
        audio_tid_ = 0;
    }
    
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
        if (audio_tid_) {
            pthread_join(audio_tid_, nullptr);
            audio_tid_ = 0;
        }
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
        
        if (pthread_create(&audio_tid_, nullptr, audioThreadFunc, this) != 0) {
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
        if (audio_tid_) {
            pthread_join(audio_tid_, nullptr);
            audio_tid_ = 0;
        }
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
        
        if (pthread_create(&audio_tid_, nullptr, audioThreadFunc, this) != 0) {
            ERROR_PRINT("Failed to create audio thread\n");
            playing_ = false;
            return false;
        }
    }
    
    return true;
}

void* AudioPlayer::audioThreadFunc(void* arg) {
    AudioPlayer* player = static_cast<AudioPlayer*>(arg);
    player->audioThread();
    return nullptr;
}

void AudioPlayer::audioThread() {
    int track = current_track_;
    lsn_t first_lsn, last_lsn, current_lsn;
    char buffer[BUFFER_SIZE];
    
    first_lsn = drive_.getTrackFirstSector(track);
    last_lsn = drive_.getTrackLastSector(track);
    
    if (first_lsn == (lsn_t)-1 || last_lsn == (lsn_t)-1) {
        ERROR_PRINT("Invalid track %d\n", track);
        return;
    }
    
    current_lsn = (resume_lsn_ > 0) ? resume_lsn_.load() : first_lsn;
    logVerbose("audio_thread: start_lsn=%ld (resume_lsn=%ld)\n", 
               (long)current_lsn, (long)resume_lsn_.load());
    
    resume_skip_frames_ = 0;
    
    bool completed_track = false;
    while (playing_ && !stop_requested_ && current_lsn <= last_lsn) {
        resume_lsn_ = current_lsn;
        
        if (paused_) {
            usleep(100000);
            continue;
        }
        
        int ret = drive_.readSector(buffer, current_lsn, 1);
        if (ret != 1) {
            ERROR_PRINT("Read error at LSN %ld, ret=%d\n", (long)current_lsn, ret);
            break;
        }
        
        if (output_.isInitialized()) {
            const char* data_ptr = buffer;
            int frames_to_write = FRAMES_PER_SECTOR;
            
            if (resume_skip_frames_ > 0) {
                if (resume_skip_frames_ >= FRAMES_PER_SECTOR) {
                    resume_skip_frames_ = 0;
                    current_lsn++;
                    continue;
                }
                data_ptr = buffer + (resume_skip_frames_.load() * 4);
                frames_to_write = FRAMES_PER_SECTOR - resume_skip_frames_;
                resume_skip_frames_ = 0;
                logVerbose("resume: skipping %d frames\n", frames_to_write);
            }
            
            snd_pcm_sframes_t written = output_.write(data_ptr, frames_to_write);
            if (written < 0) {
                // If stop was requested, don't try to recover or log errors
                if (stop_requested_) {
                    logVerbose("Stop requested, exiting audio thread\n");
                    break;
                }
                snd_pcm_sframes_t rec = output_.recover(written);
                if (rec < 0) {
                    // Double-check stop_requested_ before logging (another thread might have called stop)
                    if (!stop_requested_) {
                        ERROR_PRINT("ALSA: write recovery failed: %s\n", snd_strerror(rec));
                    }
                    break;
                }
                logVerbose("ALSA recovered from error\n");
            } else if (written == 0) {
                usleep(1000);
            } else if (spectrum_adapter_ && written > 0) {
                // Alimenter l'analyseur de spectre avec les données audio
                spectrum_adapter_->push_audio_samples((const int16_t*)data_ptr, written);
            }
        } else {
            if (write(STDOUT_FILENO, buffer, CDIO_CD_FRAMESIZE_RAW) != CDIO_CD_FRAMESIZE_RAW) {
                break;
            }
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
    lsn_t current_lsn = resume_lsn_.load();
    if (current_lsn == 0) {
        return 0;
    }
    // Get first sector of current track to calculate offset
    int track = current_track_;
    lsn_t first_lsn = drive_.getTrackFirstSector(track);
    if (first_lsn == (lsn_t)-1) {
        return 0;
    }
    // Calculate elapsed sectors and convert to seconds (75 sectors/sec in CD audio)
    lsn_t elapsed_sectors = (current_lsn > first_lsn) ? (current_lsn - first_lsn) : 0;
    return static_cast<int>(elapsed_sectors / 75);
}

