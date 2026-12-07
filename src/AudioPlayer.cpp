#include "AudioPlayer.hpp"
#include "Debug.hpp"
#include "SectorReadAhead.hpp"
#include "../core/spectrum_lcd_adapter.h"
#include "../core/equalizer.h"
#include "../core/volume_law.h"
#include <algorithm>
#include <vector>
#include <cstdio>
#include <cstdarg>
#include <chrono>
#include <memory>
#include <system_error>

void AudioPlayer::setVolume(int volume) {
    volume_ = std::clamp(volume, 0, 100);
    target_gain_ = cdp::volumeGain(volume_, muted_);
}

void AudioPlayer::setMuted(bool muted) {
    muted_ = muted;
    target_gain_ = cdp::volumeGain(volume_, muted_);
}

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
    
    // La sortie a pu être rendue lors d'une bascule vers l'autre appareil
    if (output_.isInitialized() || output_.initialize()) {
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
    const int track = current_track_;
    // Après la dernière piste, retour à la première
    return changeTrack(track >= drive_.getTrackCount() ? 1 : track + 1);
}

bool AudioPlayer::previousTrack() {
    const int track = current_track_;
    // Avant la première piste, passage à la dernière
    return changeTrack(track <= 1 ? drive_.getTrackCount() : track - 1);
}

// En lecture, la nouvelle piste démarre aussitôt ; en pause ou à l'arrêt, elle
// attend la demande de lecture. Dans tous les cas elle part de son début
bool AudioPlayer::changeTrack(int track) {
    const bool was_playing = playing_;

    if (was_playing) {
        stop_requested_ = true;
    }
    // Le thread ne doit plus écrire la position de reprise après sa remise à zéro
    joinAudioThread();

    current_track_ = track;
    // La position de reprise appartenait à la piste quittée
    resume_lsn_ = 0;
    resume_skip_frames_ = 0;

    if (was_playing) {
        stop_requested_ = false;
        playing_ = true;
        paused_ = false;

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
    std::vector<int16_t> gain_buffer;
    std::vector<int16_t> eq_buffer;
    // un lecteur de CD lit à 44,1 kHz
    cdp::Equalizer equalizer(cdp::equalizerSettings(cdp::EqDevice::Cd));
    float applied_gain = target_gain_.load();
    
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
            
            // Egaliseur, avant le volume ; le spectre reste avant lui
            const int16_t* sound_ptr = data_ptr;
            if (cdp::equalizerSettings(cdp::EqDevice::Cd).active()) {
                eq_buffer.assign(data_ptr, data_ptr + static_cast<size_t>(frames_to_write) * 2);
                equalizer.process(eq_buffer.data(), static_cast<size_t>(frames_to_write), 44100);
                sound_ptr = eq_buffer.data();
            }
            // Gain : copie des echantillons, sauf en passage direct (100, sans muet)
            const float target = target_gain_.load();
            const int16_t* out_ptr = sound_ptr;
            if (target != 1.0f || applied_gain != 1.0f) {
                gain_buffer.resize(static_cast<size_t>(frames_to_write) * 2);
                const float step = (target - applied_gain) / static_cast<float>(frames_to_write);
                float g = applied_gain;
                for (int f = 0; f < frames_to_write; ++f) {
                    g += step;
                    for (int c = 0; c < 2; ++c) {
                        const float v = static_cast<float>(sound_ptr[f * 2 + c]) * g;
                        gain_buffer[static_cast<size_t>(f) * 2 + c] = static_cast<int16_t>(
                            std::clamp(v, -32768.0f, 32767.0f));
                    }
                }
                applied_gain = target;
                out_ptr = gain_buffer.data();
            }
            const long written = output_.write(out_ptr, static_cast<size_t>(frames_to_write));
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

