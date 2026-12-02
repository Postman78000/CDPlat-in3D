#pragma once

// Sortie PCM en virgule flottante au taux natif du périphérique (cahier du
// lecteur USB, EF-FMT-02, 10 et 11). AudioOutput (44,1 kHz, 16 bits) reste la
// sortie du lecteur de CD et du tuner

#include <cstddef>
#include <memory>
#include <string>

namespace cdp {

class IPcmSource {
public:
    virtual ~IPcmSource() = default;
    // Remplit `frameCount` trames stéréo entrelacées. Appelée par le fil audio :
    // ni allocation, ni verrou, ni entrée/sortie
    virtual void render(float* frames, size_t frameCount) noexcept = 0;
};

class IPcmOutput {
public:
    virtual ~IPcmOutput() = default;
    // Ouvre le périphérique et commence à demander du son à `source`
    virtual bool open(IPcmSource& source, std::string& error) = 0;
    // Libère le périphérique ; `source` n'est plus appelée au retour
    virtual void close() = 0;
    // Taux natif retenu à l'ouverture ; 48000 si la sortie n'est pas ouverte
    virtual unsigned sampleRate() const = 0;
    // Trames demandées à la source mais pas encore entendues (estimation)
    virtual unsigned latencyFrames() const = 0;
    // true : le périphérique ne fonctionne plus ; il faut le fermer et le rouvrir
    virtual bool failed() const = 0;
    virtual std::string deviceName() const = 0;
};

constexpr unsigned kDefaultPcmRate = 48000;

// Sortie du système : miniaudio sous Windows, ALSA sous Linux. `device` :
// « default » ou un périphérique ALSA (BlueALSA compris)
std::unique_ptr<IPcmOutput> makeDevicePcmOutput(const std::string& device);

// Périphérique de sortie choisi dans le programme (bouton Bluetooth du lecteur de
// CD) : le lecteur USB le suit sans dépendre du lecteur de CD
std::string audioDeviceName();
void setAudioDeviceName(const std::string& device);

#if defined(__linux__)
// DAC USB reconnu parmi les cartes ALSA, en « plughw:c,d » ; vide : aucun
std::string detectUsbPlaybackDevice();
#endif

} // namespace cdp
