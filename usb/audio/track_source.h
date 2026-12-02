#pragma once

// Un fichier audio décodé en stéréo flottante, à la fréquence du fichier, sans
// le délai d'encodeur ni le remplissage final (EF-FMT-01, 03 à 06, 09)

#include "replay_gain.h"

#include "plugins/common/aac/aac_chain.h"
#include "usb/io/buffered_reader.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cdpusb {

struct TrackInfo {
    std::string codec;      // « FLAC », « MP3 », « AAC », « ALAC », « WAV »…
    int sampleRate{0};      // fréquence décodée
    int channels{0};        // du fichier, avant le passage en stéréo
    int bits{0};            // 0 : format avec perte
    int bitrateKbps{0};     // 0 : inconnu
    double duration{0};     // secondes ; 0 : inconnue
    std::string decoder;    // décodeur AAC employé ; vide : FFmpeg du programme
    ReplayGainTags replayGain;
};

// « FLAC 24/96 », « MP3 320 kbps » (EF-FMT-06)
std::string formatLabel(const TrackInfo& info);

enum class OpenResult {
    Ok,
    Unreadable,     // « ILLISIBLE » : sauté
    NoAudio,        // aucune piste audio : ignoré
    NoAacDecoder,   // « DÉCODEUR AAC ABSENT » : réessayé au lancement suivant
    NetworkStalled  // la lecture ne revient pas (partage perdu) : « RÉSEAU INDISPONIBLE »
};

// Lecture par un fil d'E/S abandonnable (§3.4). Sans elle, FFmpeg lit le fichier
// directement : outils et tests seulement
struct SourceIo {
    using BackendFactory =
        std::function<std::unique_ptr<IFileBackend>(const std::filesystem::path&)>;
    IoPolicy policy;
    std::shared_ptr<IoCancel> cancel;
    BackendFactory backend;     // vide : fichier du système (les tests y glissent une panne)
};

// Retard ajouté par un décodeur AAC, en échantillons décodés, mesuré avec le
// fichier de référence des tests (EF-FMT-09)
int aacDecoderDelay(const std::string& decoder);

class TrackSource {
public:
    TrackSource();
    ~TrackSource();
    TrackSource(const TrackSource&) = delete;
    TrackSource& operator=(const TrackSource&) = delete;

    // `aac` : chaîne de décodeurs, utilisée par le seul fil appelant
    OpenResult open(const std::filesystem::path& file, cdpaac::AacDecoderChain& aac,
                    std::string& error, const SourceIo* io = nullptr);
    const TrackInfo& info() const;
    // Ajoute la suite du son à `stereo` (entrelacé). false : fin de la piste,
    // plus rien n'a été ajouté
    bool read(std::vector<float>& stereo);
    // Le fichier s'est révélé illisible en cours de lecture
    bool failed() const;
    // La lecture du fichier ne revient plus (réseau perdu) : ni fin ni fichier abîmé.
    // La source est à rouvrir à la position voulue
    bool stalled() const;
    // Position en secondes, à 100 ms près au moins. false : impossible
    bool seek(double seconds);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace cdpusb
