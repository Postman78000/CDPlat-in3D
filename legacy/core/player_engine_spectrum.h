#ifndef PLAYER_ENGINE_SPECTRUM_H
#define PLAYER_ENGINE_SPECTRUM_H

#include "audio_spectrum_analyzer.h"
#include <memory>
#include <vector>

/**
 * Extension du PlayerEngine pour intégrer l'analyseur de spectre
 * 
 * Cette classe montre comment intégrer l'AudioSpectrumAnalyzer
 * dans le moteur du lecteur CD existant.
 */
class PlayerEngineWithSpectrum {
public:
    /**
     * Initialise l'analyseur de spectre
     * 
     * @param num_bands Nombre de bandes (ex: 14)
     * @param stereo_mode true pour analyse stéréo L/R, false pour mono
     * @param smoothing Nombre de valeurs pour lissage temporel (1-10 recommandé)
     */
    void init_spectrum_analyzer(size_t num_bands = 14, 
                                 bool stereo_mode = false, 
                                 size_t smoothing = 5) {
        spectrum_analyzer_ = std::make_unique<AudioSpectrumAnalyzer>(
            num_bands, 
            !stereo_mode, // force_mono = inverse de stereo_mode
            smoothing
        );
        spectrum_analyzer_->start();
    }
    
    /**
     * Arrête l'analyseur de spectre
     */
    void stop_spectrum_analyzer() {
        if (spectrum_analyzer_) {
            spectrum_analyzer_->stop();
            spectrum_analyzer_.reset();
        }
    }
    
    /**
     * À appeler depuis votre callback audio (thread haute priorité)
     * 
     * Exemple d'intégration dans la boucle de lecture CD :
     * 
     * void audio_playback_loop() {
     *     int16_t buffer[2048 * 2]; // stéréo entrelacé
     *     
     *     while (playing) {
     *         // Lire le CD
     *         ssize_t frames_read = cdio_paranoia_read(...);
     *         
     *         // Envoyer à ALSA
     *         snd_pcm_writei(pcm_handle, buffer, frames_read);
     *         
     *         // Alimenter l'analyseur de spectre (NE BLOQUE PAS)
     *         feed_spectrum_analyzer(buffer, frames_read);
     *     }
     * }
     */
    void feed_spectrum_analyzer(const int16_t* samples, size_t num_frames) {
        if (spectrum_analyzer_ && spectrum_analyzer_->is_running()) {
            spectrum_analyzer_->push_audio_samples(samples, num_frames);
        }
    }
    
    /**
     * Récupère les valeurs du spectre pour affichage
     * 
     * À appeler depuis le thread d'affichage (priorité normale)
     * 
     * @return Vector de valeurs en dB (-80 à 0 dB)
     *         - Mode mono : num_bands valeurs
     *         - Mode stéréo : num_bands/2 pour L + num_bands/2 pour R
     */
    std::vector<float> get_spectrum_data() {
        if (spectrum_analyzer_) {
            return spectrum_analyzer_->get_spectrum_values();
        }
        return {};
    }
    
    /**
     * Convertit une valeur dB en amplitude 0-1 pour affichage
     */
    static float db_to_amplitude(float db) {
        // Normaliser -80dB..0dB vers 0..1
        float normalized = (db + 80.0f) / 80.0f;
        return std::clamp(normalized, 0.0f, 1.0f);
    }
    
    /**
     * Vérifie si l'analyseur est actif
     */
    bool is_spectrum_active() const {
        return spectrum_analyzer_ && spectrum_analyzer_->is_running();
    }
    
private:
    std::unique_ptr<AudioSpectrumAnalyzer> spectrum_analyzer_;
};

/**
 * Exemple d'utilisation complète dans le contexte du lecteur CD
 */
class CDPlayerWithSpectrum : public PlayerEngineWithSpectrum {
public:
    void example_integration() {
        // 1. Initialiser le spectre au démarrage
        init_spectrum_analyzer(14, true, 5); // 14 bandes, stéréo, lissage 5
        
        // 2. Dans votre boucle audio (thread priorité temps réel)
        // Cette fonction serait appelée par votre thread audio existant
        
        // 3. Dans votre boucle d'affichage (thread priorité normale)
        // Cette fonction serait appelée périodiquement (ex: 30 FPS)
    }
    
    /**
     * Thread d'affichage - rafraîchit l'écran LCD
     * À appeler à ~30 FPS depuis votre boucle d'affichage
     */
    void update_spectrum_display() {
        if (!is_spectrum_active()) {
            return;
        }
        
        // Récupérer les données du spectre
        std::vector<float> spectrum = get_spectrum_data();
        
        if (spectrum.empty()) {
            return;
        }
        
        // Mode stéréo : 2 colonnes de barres
        size_t num_bands = spectrum.size() / 2;
        
        // Dessiner le canal gauche
        for (size_t i = 0; i < num_bands; ++i) {
            float amplitude = db_to_amplitude(spectrum[i]);
            draw_spectrum_bar_left(i, amplitude);
        }
        
        // Dessiner le canal droit
        for (size_t i = num_bands; i < spectrum.size(); ++i) {
            float amplitude = db_to_amplitude(spectrum[i]);
            draw_spectrum_bar_right(i - num_bands, amplitude);
        }
    }
    
private:
    /**
     * Dessine une barre du spectre (canal gauche)
     * À implémenter selon votre système d'affichage
     */
    void draw_spectrum_bar_left(size_t band_index, float amplitude) {
        // Exemple : dessiner une barre verticale
        // int x = band_index * bar_width;
        // int height = amplitude * max_height;
        // framebuffer_draw_rect(x, lcd_height - height, bar_width, height, color_left);
        
        (void)band_index;
        (void)amplitude;
    }
    
    /**
     * Dessine une barre du spectre (canal droit)
     */
    void draw_spectrum_bar_right(size_t band_index, float amplitude) {
        // Exemple : dessiner à droite de l'écran
        // int x = lcd_width/2 + band_index * bar_width;
        // int height = amplitude * max_height;
        // framebuffer_draw_rect(x, lcd_height - height, bar_width, height, color_right);
        
        (void)band_index;
        (void)amplitude;
    }
};

#endif // PLAYER_ENGINE_SPECTRUM_H
