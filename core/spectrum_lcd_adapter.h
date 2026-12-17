#ifndef SPECTRUM_LCD_ADAPTER_H
#define SPECTRUM_LCD_ADAPTER_H

#include "audio_spectrum_analyzer.h"
#include "audio_stream.h"
#include "level_meter.h"
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

/**
 * @brief Adaptateur pour intégrer l'analyseur de spectre avec le widget LCD Equalizer
 * 
 * Convertit les valeurs de spectre (dB) en niveaux d'affichage (1-12)
 * Implémente l'interface AudioStream pour le widget EqualizerDisplay
 */
class SpectrumLCDAdapter : public AudioStream {
public:
    /**
     * @brief Constructeur de l'adaptateur
     * 
    * @param num_bands Nombre de bandes fréquences (ex: 14)
    * @param stereo Mode stéréo (true = 7L + 7R, false = mono)
    * @param smoothing Lissage temporel
    * @param max_level Valeur max d'affichage (ex: 12)
     */
    SpectrumLCDAdapter(size_t num_bands = 14, bool stereo = true, size_t smoothing = 5, int max_level = 12);
    
    /**
     * @brief Destructeur
     */
    ~SpectrumLCDAdapter();
    
    /**
     * @brief Démarre l'analyseur de spectre
     */
    void start();
    
    /**
     * @brief Arrête l'analyseur de spectre
     */
    void stop();
    
    /**
     * @brief Alimente l'analyseur avec les échantillons audio
     * À appeler depuis le callback audio (thread haute priorité)
     * 
     * @param samples Échantillons stéréo entrelacés
     * @param num_frames Nombre de frames
     */
    void push_audio_samples(const int16_t* samples, size_t num_frames);
    
    /**
     * @brief Récupère les niveaux pour affichage LCD (1-12)
     * Implémente AudioStream::getLevels()
     * 
    * @return Vector de valeurs entre 0 et max_level
    *         - Si stéréo : [L1..L7, R1..R7]
    *         - Si mono : [B1..B14]
     */
    std::vector<int> getLevels() override;
    
    /**
     * @brief Convertit une valeur dB (-70..-25 utiles) en niveau 0..maxLevel
     */
    static int dbToDisplayLevel(float db, int maxLevel);

    /**
     * @brief Vérifie si l'analyseur est actif
     */
    bool is_running() const;

    // Niveaux gauche et droit du dernier bloc entendu, en dBFS
    std::array<double, 2> levelsDb() const { return {meter_.dbfs(0), meter_.dbfs(1)}; }
    
    /**
     * @brief Récupère l'analyseur brut (accès avancé)
     */
    AudioSpectrumAnalyzer* get_analyzer() { return analyzer_.get(); }
    
private:
    LevelMeter meter_;
    std::unique_ptr<AudioSpectrumAnalyzer> analyzer_;
    std::vector<int> display_levels_;
    bool stereo_mode_;
    size_t num_bands_;
    int max_level_;
    
    int db_to_display_level(float db) const { return dbToDisplayLevel(db, max_level_); }
};

#endif // SPECTRUM_LCD_ADAPTER_H
