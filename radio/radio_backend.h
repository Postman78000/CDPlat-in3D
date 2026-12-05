#pragma once

// Ce que la logique d'écran demande au moteur du tuner. Les commandes ne
// bloquent pas ; les résultats arrivent sous forme d'événements, conservés
// jusqu'à leur lecture : aucun n'est perdu au démarrage

#include "band.h"
#include "network_status.h"
#include "preset_store.h"
#include "station_directory.h"
#include "stream_player.h"

#include <array>
#include <string>
#include <vector>

namespace webradio {

struct RadioEvent {
    enum class Type {
        StreamState,      // state
        StreamInfo,       // info
        Title,            // text : StreamTitle brut
        BandLoaded,       // band, source
        CountriesLoaded,  // countries, source
        LogoLoaded,       // text : uuid de la station ; data : image (vide : aucune)
        FullListLoaded,   // band.stations : toutes les stations du pays (band.country), par nom
        DecoderMissing,   // lines : ce qu'il faut installer
        Network           // network
    };
    Type type{Type::StreamState};
    StreamState state{StreamState::Stopped};
    StreamInfo info;
    std::string text;
    std::string data;
    Band band;
    std::vector<Country> countries;
    Source source{Source::None};
    std::vector<std::string> lines;
    NetworkInfo network;
};

class IRadioBackend {
public:
    virtual ~IRadioBackend() = default;

    virtual RadioState loadState() = 0;
    virtual void saveState(const RadioState& state) = 0;

    // Lecture
    virtual void play(const Station& station) = 0;
    virtual void pause() = 0;
    virtual void stop() = 0;
    virtual void setVolume(int volume) = 0;
    virtual void setMuted(bool muted) = 0;

    // Annuaire, sans attendre
    virtual void requestBand(const std::string& country) = 0;
    virtual void requestCountries() = 0;
    // Toutes les stations d'un pays pour la recherche par nom : événement FullListLoaded
    virtual void requestFullList(const std::string& country) { (void)country; }
    virtual void requestLogo(const Station& station) = 0;
    // Logo d'une station mémorisée, en arrière-plan : contrairement à requestLogo, il n'est pas
    // remplacé par la demande suivante. Même événement LogoLoaded en retour
    virtual void requestThumbnail(const Station& station) { (void)station; }

    // État courant
    virtual std::vector<RadioEvent> takeEvents() = 0;
    virtual StreamSnapshot snapshot() = 0;
    // Niveaux efficaces en VU (0 = référence), gauche puis droite ; très bas au
    // silence
    virtual std::array<double, 2> vuLevels() { return {-120.0, -120.0}; }
    // Niveaux de l'analyseur de spectre, de 0 au nombre de segments
    virtual std::vector<int> spectrumLevels() { return {}; }
};

} // namespace webradio
