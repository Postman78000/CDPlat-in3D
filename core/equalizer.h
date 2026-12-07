#pragma once

// Égaliseur graphique à 31 bandes (tiers d'octave, 20 Hz à 20 kHz, ±12 dB), commun au lecteur
// de CD, au tuner et au lecteur USB. Réglages : EqualizerSettings (lisibles sans verrou par le
// fil audio) ; traitement : Equalizer, une instance par chaîne audio. Chaque appareil a ses
// réglages et son préréglage, enregistrés dans le dossier des réglages de l'utilisateur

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

    // Réglages courants ou préréglage, lus et écrits dans `file`
    bool load(const std::filesystem::path& file);
    bool save(const std::filesystem::path& file) const;

private:
    std::array<std::atomic<int>, kEqBands> tenths_{};   // dixièmes de dB
    std::atomic<bool> enabled_{true};
    std::atomic<unsigned> version_{1};
};

enum class EqDevice { Cd, Tuner, Usb };

// Réglages de l'appareil dans ce module (programme ou plugin), relus par syncEqualizerFromDisk().
// Fichiers egaliseur_<appareil>.json et egaliseur_preset_<appareil>.json ; un appareil sans
// fichier reprend celui, commun, des versions précédentes
EqualizerSettings& equalizerSettings(EqDevice device);
std::filesystem::path equalizerFile(EqDevice device);
std::filesystem::path equalizerPresetFile(EqDevice device);
void syncEqualizerFromDisk(EqDevice device);
bool saveEqualizerToDisk(EqDevice device);
// Préréglage : enregistre les réglages courants / les remplace par ceux du fichier
bool savePreset(EqDevice device);
bool loadPreset(EqDevice device);
bool presetExists(EqDevice device);

// Courbe propre à l'album en cours (lecteur USB). Elle remplace les réglages de l'utilisateur
// sans les écraser : tant qu'elle est en place, le fichier du lecteur USB garde les siens (seul
// l'interrupteur y est mis à jour) et ses retouches sont à reprendre par takeAlbumCurveEdit().
// `style` : style prédéfini appliqué ; -1 : courbe retouchée par l'utilisateur pour cet album
void beginAlbumCurve(const EqGains& gains, int style);
void endAlbumCurve();   // remet les réglages de l'utilisateur
bool albumCurve(int& style);
bool takeAlbumCurveEdit(EqGains& gains);

// Filtre : bandes en cascade (biquads « peaking »), deux voies. Sans allocation après
// construction ; à appeler depuis un seul fil
class Equalizer {
public:
    explicit Equalizer(EqualizerSettings& settings);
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
