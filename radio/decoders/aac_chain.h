#pragma once

// Choix du décodeur AAC : essai dans l'ordre configuré, préférence pour un
// décodeur qui prend en charge le profil du flux, repli après une panne (§3.14)

#include "aac_decoder.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace webradio {

class AacDecoderChain {
public:
    using Factory = std::function<std::unique_ptr<IAacDecoder>(const std::string& name)>;

    // `order` vide : ordre par défaut du système. Les noms inconnus de la
    // fabrique sont ignorés
    AacDecoderChain(std::vector<std::string> order, Factory factory);
    static AacDecoderChain system(std::vector<std::string> order, const AacOptions& options);

    struct Choice {
        std::unique_ptr<IAacDecoder> decoder;   // ouvert ; nul si aucun
        bool partial{false};   // profil lu en AAC-LC seulement
    };
    // Premier décodeur utilisable pour ce profil. Le choix est mémorisé jusqu'à
    // la fin de la session
    Choice open(const AacConfig& config, AacProfile profile);
    // Panne d'ouverture ou de décodage : écarté jusqu'à la fin de la session
    void exclude(const std::string& name);

    struct Report {
        std::string name;
        AacProbe probe;
        bool excluded{false};
    };
    std::vector<Report> report();

private:
    struct Entry {
        std::string name;
        bool probed{false};
        bool excluded{false};
        AacProbe probe;
    };
    const AacProbe& probe(Entry& entry);

    Factory factory_;
    std::vector<Entry> entries_;
    std::string chosen_[2];   // mémorisé par famille de profil : LC, HE
};

} // namespace webradio
