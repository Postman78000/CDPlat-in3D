#pragma once

// Égaliseur graphique à 31 bandes (tiers d'octave, 20 Hz à 20 kHz, ±12 dB), commun au lecteur
// de CD, au tuner et au lecteur USB. Réglages : EqualizerSettings (lisibles sans verrou par le
// fil audio) ; traitement : Equalizer, une instance par chaîne audio. Les réglages courants et
// le fichier de préréglage sont enregistrés dans le dossier des réglages de l'utilisateur ;
// chaque appareil relit le fichier à sa mise en marche, pour suivre les autres

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace cdp {

constexpr int kEqBands = 31;
constexpr float kEqRangeDb = 12.0f;
constexpr float kEqStepDb = 0.5f;

// Fréquence centrale de la bande (Hz) et son étiquette (« 31 », « 1,25k »...)
float eqBandFrequency(int band);
std::string eqBandLabel(int band);

using EqGains = std::array<float, kEqBands>;   // dB, par pas de kEqStepDb

// Styles de musique prédéfinis : courbes de référence à 10 bandes (31 Hz à 16 kHz) des
// égaliseurs courants, étendues aux 31 bandes par interpolation sur l'échelle des fréquences.
// Embarqués : ils fonctionnent hors ligne
constexpr int kEqStyleCount = 10;
// Identifiant (« rock », « jazz »...), clé du texte egaliseur.style.<id>
const char* eqStyleId(int style);
EqGains eqStyleGains(int style);

class EqualizerSettings {
public:
    // Valeur bornée à ±12 dB et arrondie au pas
    void setGain(int band, float db);
    float gain(int band) const;
    EqGains gains() const;
    void setGains(const EqGains& gains);
    void reset();   // tout à 0 dB
    void setEnabled(bool enabled);
    bool enabled() const { return enabled_.load(std::memory_order_relaxed); }
    // Change à chaque modification : le fil audio recalcule alors ses filtres
    unsigned version() const { return version_.load(std::memory_order_acquire); }
    // true : au moins une bande est réglée
    bool active() const;

    // Réglages courants (egaliseur.json) et préréglage (egaliseur_preset.json) dans `directory`
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;

private:
    std::array<std::atomic<int>, kEqBands> tenths_{};   // dixièmes de dB
    std::atomic<bool> enabled_{true};
    std::atomic<unsigned> version_{1};
};

// Réglages de ce module, relus de egaliseur.json par syncEqualizerFromDisk()
EqualizerSettings& equalizerSettings();
std::filesystem::path equalizerFile();
std::filesystem::path equalizerPresetFile();
void syncEqualizerFromDisk();
bool saveEqualizerToDisk();
// Préréglage : enregistre les réglages courants / les remplace par ceux du fichier
bool savePreset();
bool loadPreset();
bool presetExists();

// Filtre : bandes en cascade (biquads « peaking »), deux voies. Sans allocation après
// construction ; à appeler depuis un seul fil
class Equalizer {
public:
    explicit Equalizer(EqualizerSettings& settings = equalizerSettings());
    // Trames stéréo entrelacées ; `rate` : taux d'échantillonnage (Hz)
    void process(float* frames, size_t frameCount, unsigned rate) noexcept;
    void process(int16_t* frames, size_t frameCount, unsigned rate) noexcept;
    void reset() noexcept;

private:
    struct Biquad {
        float b0{1}, b1{0}, b2{0}, a1{0}, a2{0};
        float z1[2]{0, 0}, z2[2]{0, 0};
    };
    void update(unsigned rate) noexcept;

    EqualizerSettings& settings_;
    std::array<Biquad, kEqBands> filters_{};
    std::array<bool, kEqBands> used_{};
    unsigned version_{0};
    unsigned rate_{0};
    bool anyUsed_{false};
};

} // namespace cdp
