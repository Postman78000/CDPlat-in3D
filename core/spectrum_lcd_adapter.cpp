#include "spectrum_lcd_adapter.h"
#include <cmath>
#include <algorithm>

SpectrumLCDAdapter::SpectrumLCDAdapter(size_t num_bands, bool stereo, size_t smoothing, int max_level)
    : analyzer_(std::make_unique<AudioSpectrumAnalyzer>(num_bands, !stereo, smoothing))
    , display_levels_(num_bands, 0)
    , stereo_mode_(stereo)
    , num_bands_(num_bands)
    , max_level_(std::max(1, max_level))
{
    std::fill(display_levels_.begin(), display_levels_.end(), 0);
}

SpectrumLCDAdapter::~SpectrumLCDAdapter() {
    stop();
}

void SpectrumLCDAdapter::start() {
    if (analyzer_) {
        analyzer_->start();
    }
}

void SpectrumLCDAdapter::stop() {
    if (analyzer_) {
        analyzer_->stop();
    }
}

void SpectrumLCDAdapter::push_audio_samples(const int16_t* samples, size_t num_frames) {
    if (analyzer_ && analyzer_->is_running()) {
        meter_.push(samples, num_frames);
        analyzer_->push_audio_samples(samples, num_frames);
    }
}

std::vector<int> SpectrumLCDAdapter::getLevels() {
    if (!analyzer_ || !analyzer_->is_running()) {
        std::fill(display_levels_.begin(), display_levels_.end(), 0);
        return display_levels_;
    }
    
    // Récupérer les valeurs du spectre en dB
    auto spectrum = analyzer_->get_spectrum_values();
    
    if (spectrum.empty()) {
        std::fill(display_levels_.begin(), display_levels_.end(), 0);
        return display_levels_;
    }
    
    // Remplir le tableau de sortie
    const size_t count = std::min(spectrum.size(), display_levels_.size());
    for (size_t i = 0; i < count; ++i) {
        display_levels_[i] = db_to_display_level(spectrum[i]);
    }

    if (count < display_levels_.size()) {
        std::fill(display_levels_.begin() + static_cast<long>(count), display_levels_.end(), 0);
    }
    
    return display_levels_;
}

int SpectrumLCDAdapter::dbToDisplayLevel(float db, int maxLevel) {
    // Les décibels sont DÉJÀ une échelle logarithmique
    // D'après les mesures réelles : plage observée de -70 à -30 dB
    constexpr float DB_MIN = -70.0f;  // Silence/bruit de fond
    constexpr float DB_MAX = -25.0f;  // Pics forts (un peu au-dessus des -30 observés)
    
    db = std::clamp(db, DB_MIN, DB_MAX);
    
    // Mapping linéaire de la plage dB (qui est déjà logarithmique) vers les niveaux
    float normalized = (db - DB_MIN) / (DB_MAX - DB_MIN); // 0.0 à 1.0
    
    // PAS de courbe de compression supplémentaire car dB = échelle log
    int level = static_cast<int>(normalized * static_cast<float>(maxLevel));
    return std::clamp(level, 0, maxLevel);
}

bool SpectrumLCDAdapter::is_running() const {
    return analyzer_ && analyzer_->is_running();
}
