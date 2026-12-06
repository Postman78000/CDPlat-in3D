#pragma once

// Décodage AAC par une bibliothèque du système ou installée par l'utilisateur
// (règle 8, §3.14). Le programme n'en fournit aucune : toutes sont chargées à
// l'exécution

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cdpaac {

enum AacProfile : unsigned { kAacLc = 1, kHeAac = 2, kHeAacV2 = 4 };

// Mise en trames du flux AAC
enum class AacFraming { Adts, Raw, Latm };

struct AacConfig {
    AacFraming framing{AacFraming::Adts};
    std::vector<uint8_t> extradata;   // AudioSpecificConfig, pour Raw
    int sampleRate{44100};            // indication du conteneur
    int channels{2};
};

struct PcmBlock {
    std::vector<float> samples;   // entrelacés
    int sampleRate{0};
    int channels{0};

    void clear() { samples.clear(); }
};

struct AacProbe {
    bool available{false};
    unsigned profiles{0};   // combinaison d'AacProfile
    std::string detail;     // bibliothèque trouvée, ou cause de l'absence
};

class IAacDecoder {
public:
    virtual ~IAacDecoder() = default;
    virtual std::string name() const = 0;
    virtual AacProbe probe() = 0;
    virtual bool open(const AacConfig& config, std::string& error) = 0;
    // Décode une trame ; `out` reçoit le PCM disponible, éventuellement aucun
    // (le décodeur peut avoir du retard). false : trame refusée
    virtual bool decode(const uint8_t* data, size_t size, PcmBlock& out) = 0;
    // Fin du flux : `out` reçoit le PCM encore retenu par le décodeur. Celui-ci
    // doit ensuite être rouvert avant de décoder à nouveau
    virtual bool drain(PcmBlock& out) = 0;
    virtual void flush() = 0;
    virtual void close() = 0;
};

// Réglages communs aux fabriques
struct AacOptions {
    std::string ffmpegDir;   // Windows : dossier du FFmpeg de l'utilisateur
};

// « mediafoundation », « mediacodec », « ffmpeg », « fdk » ou « gstreamer » ; nul si le nom est
// inconnu ou sans objet sur ce système
std::unique_ptr<IAacDecoder> makeAacDecoder(const std::string& name, const AacOptions& options);
// Ordre d'essai par défaut du système
std::vector<std::string> defaultAacOrder();

// Fabriques propres à chaque bibliothèque
std::unique_ptr<IAacDecoder> makeLibavAac(const std::string& name, const std::string& codec,
                                          const AacOptions& options);
std::unique_ptr<IAacDecoder> makeMediaFoundationAac();
std::unique_ptr<IAacDecoder> makeGstreamerAac();
std::unique_ptr<IAacDecoder> makeMediaCodecAac();   // Android

// Trame brute (AudioSpecificConfig) précédée d'un en-tête ADTS. false :
// configuration non représentable en ADTS
bool adtsFromRaw(const std::vector<uint8_t>& audioSpecificConfig, const uint8_t* data,
                 size_t size, std::vector<uint8_t>& out);
// Fréquence et nombre de canaux annoncés par un en-tête ADTS
bool parseAdtsHeader(const uint8_t* data, size_t size, int& sampleRate, int& channels);

} // namespace cdpaac
