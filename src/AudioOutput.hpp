#ifndef AUDIO_OUTPUT_HPP
#define AUDIO_OUTPUT_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

// Sortie PCM 44,1 kHz, 16 bits, stéréo. Backend choisi à la compilation :
// CDP_AUDIO_ALSA ou CDP_AUDIO_MINIAUDIO.
class AudioOutput {
public:
    explicit AudioOutput(std::string deviceName = "default");
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    bool initialize();
    void close();
    bool prepare();
    void stop();     // abandonne les échantillons en attente ; débloque write()
    bool setDevice(const std::string& deviceName);
    const std::string& getDevice() const { return device_name_; }
    bool isInitialized() const;

    // Écriture bloquante de `frameCount` trames stéréo entrelacées.
    // Retourne le nombre de trames écrites, ou une valeur négative en erreur.
    long write(const int16_t* frames, size_t frameCount);
    bool recover(long error);          // true si l'on peut continuer à écrire
    std::string lastError() const;     // description de la dernière erreur

private:
    static constexpr unsigned int SAMPLE_RATE = 44100;
    static constexpr unsigned int CHANNELS = 2;

    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::string device_name_;
};

#endif // AUDIO_OUTPUT_HPP
