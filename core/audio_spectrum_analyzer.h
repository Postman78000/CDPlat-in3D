#ifndef AUDIO_SPECTRUM_ANALYZER_H
#define AUDIO_SPECTRUM_ANALYZER_H

#include <atomic>
#include <thread>
#include <vector>
#include <memory>
#include <mutex>
#include <cstdint>
#include <fftw3.h>

/**
 * @brief Analyseur de spectre audio temps réel avec architecture Producteur-Consommateur
 * 
 * Utilise un ring buffer lock-free pour découpler la capture audio (thread haute priorité)
 * de l'analyse FFT (thread priorité normale), évitant ainsi les xruns.
 */
class AudioSpectrumAnalyzer {
public:
    /**
     * @brief Constructeur de l'analyseur de spectre
     * 
     * @param num_bands Nombre de bandes de fréquences à analyser (ex: 14)
     * @param force_mono Si true, convertit stéréo en mono; si false, analyse séparée L/R
     * @param values_per_band Nombre de valeurs moyennées par bande (pour lissage temporel)
     */
    AudioSpectrumAnalyzer(size_t num_bands, bool force_mono, size_t values_per_band);
    
    /**
     * @brief Destructeur - libère les ressources et arrête les threads
     */
    ~AudioSpectrumAnalyzer();
    
    // Suppression de la copie (car gère des threads et ressources FFTW)
    AudioSpectrumAnalyzer(const AudioSpectrumAnalyzer&) = delete;
    AudioSpectrumAnalyzer& operator=(const AudioSpectrumAnalyzer&) = delete;
    
    /**
     * @brief Démarre l'analyse (lance le thread d'analyse)
     */
    void start();
    
    /**
     * @brief Arrête l'analyse (arrête le thread d'analyse)
     */
    void stop();
    
    /**
     * @brief Pousse des échantillons audio dans le ring buffer
     * 
     * Fonction appelée par le thread audio (haute priorité).
     * Ne doit JAMAIS bloquer.
     * 
     * @param samples Tableau d'échantillons stéréo entrelacés (L, R, L, R, ...)
     * @param num_frames Nombre de frames stéréo (2 samples par frame)
     */
    void push_audio_samples(const int16_t* samples, size_t num_frames);
    
    /**
     * @brief Récupère les valeurs du spectre pour affichage
     * 
     * @return Vector des valeurs en dB pour chaque bande
     *         Si mono: num_bands valeurs
     *         Si stéréo: num_bands valeurs (num_bands/2 pour L + num_bands/2 pour R)
     */
    std::vector<float> get_spectrum_values();
    
    /**
     * @brief Vérifie si l'analyseur est actif
     */
    bool is_running() const { return running_.load(std::memory_order_acquire); }
    
private:
    // Configuration
    static constexpr size_t SAMPLE_RATE = 44100;
    static constexpr size_t FFT_SIZE = 2048;
    static constexpr size_t RING_BUFFER_SIZE = 8192; // Doit être puissance de 2
    static constexpr float MIN_DB = -80.0f;
    static constexpr float MAX_DB = 0.0f;
    
    // Paramètres
    size_t num_bands_;
    bool force_mono_;
    size_t values_per_band_;
    
    // Ring Buffer lock-free (circular buffer)
    std::unique_ptr<int16_t[]> ring_buffer_;
    std::atomic<size_t> write_index_{0};
    std::atomic<size_t> read_index_{0};
    
    // Thread d'analyse
    std::thread analysis_thread_;
    std::atomic<bool> running_{false};
    
    // Buffers FFT et plans FFTW
    std::unique_ptr<double[]> fft_input_left_;
    std::unique_ptr<double[]> fft_input_right_;
    fftw_complex* fft_output_left_;
    fftw_complex* fft_output_right_;
    fftw_plan plan_left_;
    fftw_plan plan_right_;
    
    // Fenêtre de Hann pour la FFT
    std::unique_ptr<double[]> hann_window_;
    
    // Résultats du spectre
    std::vector<float> spectrum_values_;
    std::mutex spectrum_values_mutex_;
    std::atomic<bool> spectrum_ready_{false};
    
    // Historique pour moyennage temporel
    std::vector<std::vector<float>> value_history_;
    size_t history_index_{0};
    
    /**
     * @brief Fonction exécutée par le thread d'analyse
     */
    void analysis_thread_function();
    
    /**
     * @brief Lit des échantillons du ring buffer sans bloquer
     * 
     * @param output Buffer de sortie (stéréo entrelacé)
     * @param num_frames Nombre de frames à lire
     * @return Nombre de frames effectivement lues
     */
    size_t read_from_ring_buffer(int16_t* output, size_t num_frames);
    
    /**
     * @brief Calcule le nombre de samples disponibles dans le ring buffer
     */
    size_t available_samples() const;
    
    /**
     * @brief Applique la fenêtre de Hann et prépare les données pour FFT
     * 
     * @param samples Échantillons stéréo entrelacés
     * @param num_frames Nombre de frames
     */
    void prepare_fft_input(const int16_t* samples, size_t num_frames);
    
    /**
     * @brief Exécute la FFT et calcule les magnitudes
     */
    void compute_fft();
    
    /**
     * @brief Groupe les bins FFT en bandes de fréquences
     * 
     * @param fft_output Sortie FFT complexe
     * @param num_output_bands Nombre de bandes à produire
     * @return Vector des magnitudes moyennes par bande
     */
    std::vector<float> group_into_bands(fftw_complex* fft_output, size_t num_output_bands);
    
    /**
     * @brief Convertit une magnitude linéaire en décibels
     * 
     * @param magnitude Magnitude linéaire
     * @return Valeur en dB (limitée entre MIN_DB et MAX_DB)
     */
    float magnitude_to_db(float magnitude);
    
    /**
     * @brief Initialise la fenêtre de Hann
     */
    void initialize_hann_window();
    
    /**
     * @brief Calcule les limites de bins pour chaque bande (échelle logarithmique)
     * 
     * @param num_output_bands Nombre de bandes
     * @return Vector de paires (début_bin, fin_bin) pour chaque bande
     */
    std::vector<std::pair<size_t, size_t>> calculate_band_limits(size_t num_output_bands);
};

#endif // AUDIO_SPECTRUM_ANALYZER_H
