#pragma once

// Destination du PCM du tuner : 44,1 kHz, 16 bits, stéréo. Toutes les méthodes
// sont appelées par le seul fil de sortie du lecteur de flux

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace webradio {

constexpr int kOutputRate = 44100;
constexpr int kOutputChannels = 2;

class IAudioSink {
public:
    virtual ~IAudioSink() = default;
    virtual bool open(std::string& error) = 0;
    // Écriture bloquante. false : la sortie ne fonctionne plus
    virtual bool write(const int16_t* frames, size_t frameCount) = 0;
    // Libère le périphérique
    virtual void close() = 0;
};

// Sortie du système (AudioOutput, bibliothèque commune)
std::unique_ptr<IAudioSink> makeDeviceSink(const std::string& device = "default");

} // namespace webradio
