#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES  // M_PI avec MSVC
#endif
#include "audio_spectrum_analyzer.h"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <iostream>

AudioSpectrumAnalyzer::AudioSpectrumAnalyzer(size_t num_bands, bool force_mono, size_t values_per_band)
    : num_bands_(num_bands)
    , force_mono_(force_mono)
    , values_per_band_(values_per_band)
    , ring_buffer_(new int16_t[RING_BUFFER_SIZE * 2]) // x2 pour stéréo
    , fft_input_left_(new double[FFT_SIZE])
    , fft_input_right_(new double[FFT_SIZE])
    , hann_window_(new double[FFT_SIZE])
{
    // Allouer les buffers de sortie FFT
    fft_output_left_ = fftw_alloc_complex(FFT_SIZE);
    fft_output_right_ = fftw_alloc_complex(FFT_SIZE);
    
    // Créer les plans FFTW (Real to Complex)
    plan_left_ = fftw_plan_dft_r2c_1d(FFT_SIZE, fft_input_left_.get(), fft_output_left_, FFTW_ESTIMATE);
    plan_right_ = fftw_plan_dft_r2c_1d(FFT_SIZE, fft_input_right_.get(), fft_output_right_, FFTW_ESTIMATE);
    
    // Initialiser la fenêtre de Hann
    initialize_hann_window();
    
    // Initialiser le vecteur de résultats
    spectrum_values_.resize(num_bands_, 0.0f);
    
    // Initialiser l'historique pour le moyennage temporel
    value_history_.resize(values_per_band_);
    for (auto& history : value_history_) {
        history.resize(num_bands_, 0.0f);
    }
    
    // Initialiser le ring buffer à zéro
    std::memset(ring_buffer_.get(), 0, RING_BUFFER_SIZE * 2 * sizeof(int16_t));
}

AudioSpectrumAnalyzer::~AudioSpectrumAnalyzer() {
    stop();
    
    // Libérer les ressources FFTW
    if (plan_left_) fftw_destroy_plan(plan_left_);
    if (plan_right_) fftw_destroy_plan(plan_right_);
    if (fft_output_left_) fftw_free(fft_output_left_);
    if (fft_output_right_) fftw_free(fft_output_right_);
}

void AudioSpectrumAnalyzer::start() {
    if (running_.load(std::memory_order_acquire)) {
        return; // Déjà démarré
    }
    
    running_.store(true, std::memory_order_release);
    analysis_thread_ = std::thread(&AudioSpectrumAnalyzer::analysis_thread_function, this);
}

void AudioSpectrumAnalyzer::stop() {
    if (!running_.load(std::memory_order_acquire)) {
        return; // Déjà arrêté
    }
    
    running_.store(false, std::memory_order_release);
    
    if (analysis_thread_.joinable()) {
        analysis_thread_.join();
    }
}

void AudioSpectrumAnalyzer::push_audio_samples(const int16_t* samples, size_t num_frames) {
    size_t write_idx = write_index_.load(std::memory_order_acquire);
    size_t read_idx = read_index_.load(std::memory_order_acquire);
    
    // Calculer l'espace disponible dans le ring buffer
    size_t available_space;
    if (write_idx >= read_idx) {
        available_space = RING_BUFFER_SIZE - (write_idx - read_idx) - 1;
    } else {
        available_space = read_idx - write_idx - 1;
    }
    
    // Si pas assez d'espace, on abandonne les échantillons (mieux que de bloquer)
    if (available_space < num_frames) {
        return;
    }
    
    // Copier les échantillons dans le ring buffer
    for (size_t i = 0; i < num_frames; ++i) {
        size_t idx = (write_idx + i) & (RING_BUFFER_SIZE - 1); // Masque pour modulo rapide
        ring_buffer_[idx * 2] = samples[i * 2];       // Canal gauche
        ring_buffer_[idx * 2 + 1] = samples[i * 2 + 1]; // Canal droit
    }
    
    // Mettre à jour l'index d'écriture
    write_index_.store((write_idx + num_frames) & (RING_BUFFER_SIZE - 1), std::memory_order_release);
}

size_t AudioSpectrumAnalyzer::available_samples() const {
    size_t write_idx = write_index_.load(std::memory_order_acquire);
    size_t read_idx = read_index_.load(std::memory_order_acquire);
    
    if (write_idx >= read_idx) {
        return write_idx - read_idx;
    } else {
        return RING_BUFFER_SIZE - read_idx + write_idx;
    }
}

size_t AudioSpectrumAnalyzer::read_from_ring_buffer(int16_t* output, size_t num_frames) {
    size_t available = available_samples();
    size_t to_read = std::min(num_frames, available);
    
    if (to_read == 0) {
        return 0;
    }
    
    size_t read_idx = read_index_.load(std::memory_order_acquire);
    
    // Copier les échantillons du ring buffer
    for (size_t i = 0; i < to_read; ++i) {
        size_t idx = (read_idx + i) & (RING_BUFFER_SIZE - 1);
        output[i * 2] = ring_buffer_[idx * 2];       // Canal gauche
        output[i * 2 + 1] = ring_buffer_[idx * 2 + 1]; // Canal droit
    }
    
    // Mettre à jour l'index de lecture
    read_index_.store((read_idx + to_read) & (RING_BUFFER_SIZE - 1), std::memory_order_release);
    
    return to_read;
}

void AudioSpectrumAnalyzer::analysis_thread_function() {
    std::vector<int16_t> temp_buffer(FFT_SIZE * 2); // Buffer temporaire stéréo
    
    while (running_.load(std::memory_order_acquire)) {
        // Attendre qu'il y ait assez de données pour une FFT
        if (available_samples() < FFT_SIZE) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        
        // Lire les échantillons du ring buffer
        size_t frames_read = read_from_ring_buffer(temp_buffer.data(), FFT_SIZE);
        
        if (frames_read < FFT_SIZE) {
            continue; // Pas assez de données
        }
        
        // Préparer les données pour la FFT
        prepare_fft_input(temp_buffer.data(), frames_read);
        
        // Calculer la FFT
        compute_fft();
        
        // Grouper en bandes et convertir en dB
        std::vector<float> new_spectrum;
        
        if (force_mono_) {
            // Mode mono : analyser un seul canal (moyenne L+R déjà faite dans prepare_fft_input)
            new_spectrum = group_into_bands(fft_output_left_, num_bands_);
        } else {
            // Mode stéréo : analyser L et R séparément
            size_t bands_per_channel = num_bands_ / 2;
            auto left_bands = group_into_bands(fft_output_left_, bands_per_channel);
            auto right_bands = group_into_bands(fft_output_right_, bands_per_channel);
            
            // Combiner : [L1, L2, ..., Ln/2, R1, R2, ..., Rn/2]
            new_spectrum.reserve(num_bands_);
            new_spectrum.insert(new_spectrum.end(), left_bands.begin(), left_bands.end());
            new_spectrum.insert(new_spectrum.end(), right_bands.begin(), right_bands.end());
        }
        
        // Ajouter à l'historique pour moyennage temporel
        value_history_[history_index_] = new_spectrum;
        history_index_ = (history_index_ + 1) % values_per_band_;
        
        // Calculer la moyenne sur l'historique
        std::vector<float> averaged_spectrum(num_bands_, 0.0f);
        for (const auto& history : value_history_) {
            for (size_t i = 0; i < num_bands_; ++i) {
                averaged_spectrum[i] += history[i];
            }
        }
        for (size_t i = 0; i < num_bands_; ++i) {
            averaged_spectrum[i] /= static_cast<float>(values_per_band_);
        }
        
        // Mettre à jour les résultats (lus par le thread d'affichage)
        {
            std::lock_guard<std::mutex> lock(spectrum_values_mutex_);
            spectrum_values_ = averaged_spectrum;
        }
        spectrum_ready_.store(true, std::memory_order_release);
    }
}

void AudioSpectrumAnalyzer::prepare_fft_input(const int16_t* samples, size_t num_frames) {
    // Normalisation des échantillons 16-bit en double [-1.0, 1.0]
    constexpr double normalizer = 1.0 / 32768.0;
    
    if (force_mono_) {
        // Mode mono : moyenne L+R
        for (size_t i = 0; i < num_frames; ++i) {
            double left = samples[i * 2] * normalizer;
            double right = samples[i * 2 + 1] * normalizer;
            double mono = (left + right) * 0.5;
            
            // Appliquer la fenêtre de Hann
            fft_input_left_[i] = mono * hann_window_[i];
        }
    } else {
        // Mode stéréo : canaux séparés
        for (size_t i = 0; i < num_frames; ++i) {
            double left = samples[i * 2] * normalizer;
            double right = samples[i * 2 + 1] * normalizer;
            
            // Appliquer la fenêtre de Hann
            fft_input_left_[i] = left * hann_window_[i];
            fft_input_right_[i] = right * hann_window_[i];
        }
    }
}

void AudioSpectrumAnalyzer::compute_fft() {
    // Exécuter la FFT sur le canal gauche (ou mono)
    fftw_execute(plan_left_);
    
    // Si stéréo, exécuter aussi sur le canal droit
    if (!force_mono_) {
        fftw_execute(plan_right_);
    }
}

std::vector<float> AudioSpectrumAnalyzer::group_into_bands(fftw_complex* fft_output, size_t num_output_bands) {
    std::vector<float> bands(num_output_bands, 0.0f);
    
    // Calculer les limites de bins pour chaque bande (échelle logarithmique)
    auto band_limits = calculate_band_limits(num_output_bands);
    
    // Pour chaque bande, calculer la magnitude moyenne
    for (size_t band = 0; band < num_output_bands; ++band) {
        size_t start_bin = band_limits[band].first;
        size_t end_bin = band_limits[band].second;
        
        double sum_magnitude = 0.0;
        size_t num_bins = end_bin - start_bin;
        
        for (size_t bin = start_bin; bin < end_bin; ++bin) {
            double real = fft_output[bin][0];
            double imag = fft_output[bin][1];
            double magnitude = std::sqrt(real * real + imag * imag);
            sum_magnitude += magnitude;
        }
        
        // Moyenne et conversion en dB
        float avg_magnitude = static_cast<float>(sum_magnitude / num_bins);
        bands[band] = magnitude_to_db(avg_magnitude);
    }
    
    return bands;
}

float AudioSpectrumAnalyzer::magnitude_to_db(float magnitude) {
    if (magnitude < 1e-10f) {
        return MIN_DB;
    }
    
    // Normaliser la magnitude par la taille de la FFT
    // La fenêtre de Hann réduit l'amplitude d'environ 0.5, donc on compense
    constexpr float normalization_factor = static_cast<float>(FFT_SIZE) / 2.0f;
    float normalized_magnitude = magnitude / normalization_factor;
    
    // Conversion en dBFS (decibels Full Scale) : 20 * log10(magnitude normalisée)
    // 0 dBFS = signal à pleine échelle, valeurs négatives = signal plus faible
    float db = 20.0f * std::log10(normalized_magnitude);
    
    // Limiter entre MIN_DB et MAX_DB
    return std::clamp(db, MIN_DB, MAX_DB);
}

void AudioSpectrumAnalyzer::initialize_hann_window() {
    // Fenêtre de Hann : w(n) = 0.5 * (1 - cos(2*pi*n / (N-1)))
    for (size_t i = 0; i < FFT_SIZE; ++i) {
        hann_window_[i] = 0.5 * (1.0 - std::cos(2.0 * M_PI * i / (FFT_SIZE - 1)));
    }
}

std::vector<std::pair<size_t, size_t>> AudioSpectrumAnalyzer::calculate_band_limits(size_t num_output_bands) {
    std::vector<std::pair<size_t, size_t>> limits;
    limits.reserve(num_output_bands);
    
    // Fréquence max analysable (Nyquist)
    constexpr double max_freq = SAMPLE_RATE / 2.0;
    
    // Résolution fréquentielle
    constexpr double freq_resolution = static_cast<double>(SAMPLE_RATE) / FFT_SIZE;
    
    // Nombre de bins utiles (FFT réelle donne N/2 + 1 bins)
    constexpr size_t num_bins = FFT_SIZE / 2 + 1;
    
    // Fréquences min et max pour l'échelle logarithmique, jusqu'à Nyquist.
    // La composante continue (bin 0) est quasi nulle en audio : une bande réduite
    // à ce bin laissait la première barre très en retrait.
    constexpr double min_freq = 40.0;
    size_t previous_end = 1;  // le bin 0 (composante continue) est ignoré
    
    // Calculer les fréquences de coupure sur échelle logarithmique
    double log_min = std::log10(min_freq);
    double log_max = std::log10(max_freq);
    double log_step = (log_max - log_min) / num_output_bands;
    
    static bool debug_printed = false;
    if (!debug_printed) {
        debug_printed = true;
    }
    
    for (size_t band = 0; band < num_output_bands; ++band) {
        double freq_start = std::pow(10.0, log_min + band * log_step);
        double freq_end = std::pow(10.0, log_min + (band + 1) * log_step);
        
        // Convertir les fréquences en index de bins
        size_t bin_start = static_cast<size_t>(freq_start / freq_resolution);
        size_t bin_end = static_cast<size_t>(freq_end / freq_resolution);
        
        // Des bandes disjointes, même quand elles sont plus étroites qu'un bin
        bin_start = std::max(bin_start, previous_end);

        // S'assurer qu'on a au moins 1 bin par bande
        if (bin_end <= bin_start) {
            bin_end = bin_start + 1;
        }
        
        // Limiter au nombre de bins disponibles
        bin_start = std::min(bin_start, num_bins - 1);
        bin_end = std::min(bin_end, num_bins);
        
        if (!debug_printed) {
        }
        
        limits.push_back({bin_start, bin_end});
        previous_end = bin_end;
    }
    
    return limits;
}

std::vector<float> AudioSpectrumAnalyzer::get_spectrum_values() {
    std::lock_guard<std::mutex> lock(spectrum_values_mutex_);
    if (!spectrum_ready_.load(std::memory_order_acquire)) {
        // Retourner des valeurs par défaut si pas encore de données
        return std::vector<float>(num_bands_, MIN_DB);
    }
    
    return spectrum_values_;
}
