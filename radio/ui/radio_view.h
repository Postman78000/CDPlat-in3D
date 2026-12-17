#pragma once

// Modèle de vue du tuner : tout ce que les façades (3D et 2D) affichent. Il ne
// dépend pas de la façade : chacune y prend ce qu'elle montre (§2.4)

#include "radio/band.h"
#include "radio/network_status.h"
#include "radio/preset_store.h"
#include "radio/stream_player.h"

#include <nlohmann/json.hpp>

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace webradio {

struct ButtonView {
    bool pressed{false};
    bool on{false};        // voyant ou rétroéclairage allumé
    bool enabled{false};
};

struct PresetView {
    bool filled{false};
    bool active{false};    // contient la station en cours
    std::string genre;     // légende de la façade 2 ; « — » si vide
    std::string name;
    std::string uuid;
    // Logo de la station mémorisée (image encodée), partagé avec le cache ; vide : logo généré
    std::shared_ptr<const std::string> logo;
    double longPress{0};   // progression de l'appui long, 0 : aucun
};

struct CountryItem {
    std::string code;
    std::string name;
    int stationCount{0};
    bool preferred{false};
};

struct CountryPopupView {
    bool visible{false};
    bool loading{false};
    std::vector<CountryItem> items;
    int selected{0};
    std::string title;       // vide : « PAYS » ; « BLUETOOTH » pour la liste des enceintes
    bool genreMode{false};   // liste des genres (bouton GENRE) : « Tous les genres », genres, « Annuler »
};

// Recherche d'une station par les premières lettres : clavier affiché sur l'afficheur
struct SearchPopupView {
    bool visible{false};
    bool loading{false};       // liste des stations du pays en cours de chargement
    std::string text;          // lettres et chiffres saisis
    int matchCount{0};         // stations dont le nom commence par la saisie
    int selected{0};           // station montrée parmi elles (0 à matchCount - 1)
    std::string stationName;   // nom de la station montrée ; vide : aucune
    std::string pressedKey;    // touche à l'écran en cours d'appui (« A », « effacer »...)
};

struct DecoderPopupView {
    bool visible{false};
    std::vector<std::string> lines;
};

struct RadioView {
    bool power{false};
    StreamState state{StreamState::Stopped};

    // Afficheur (§2) ; chaînes en UTF-8
    std::string position;     // « P3 », « 18/64 » ou « — »
    std::string stateText;    // « EN DIRECT », « PAUSE »…
    std::string genre;        // genre de la station
    std::string format;       // « MP3 128 kbps »
    std::string station;      // nom en grands caractères
    std::string title;        // titre en cours, tags ou « — »
    std::string details;      // « 44,1 kHz · STÉRÉO · 02:47 »
    std::string message;      // prioritaire sur la ligne 1 ; vide : aucun
    std::string volumeMessage;// « VOLUME 42 » pendant le réglage
    bool splash{false};       // « INTERNET RADIO » / « PRÊT »
    int bufferPercent{0};
    bool stereo{false};
    bool hd{false};

    // Réseau et voyants
    LinkType link{LinkType::Offline};
    int networkBars{0};
    double quality{0};        // qualité de réception, 0 à 1
    bool wifiLed{false};
    bool streamLed{false};    // clignote à 2 Hz pendant la connexion
    bool recordLed{false};    // station mémorisée à l'instant

    int volume{50};
    bool muted{false};

    std::map<std::string, ButtonView> buttons;   // power, cd, country, previous…
    std::array<PresetView, kPresets> presets;

    // Bande et cadran
    std::string country;
    int bandIndex{-1};        // position de la station dans la bande
    int bandSize{0};
    std::vector<Zone> zones;

    CountryPopupView countries;
    SearchPopupView search;
    // Filtre validé : seules les stations dont le nom commence par ce texte défilent
    std::string filterText;
    int filterSize{0};
    DecoderPopupView decoder;
    bool bluetooth{false};    // une sortie Bluetooth est connectée

    // Logo (façade 1) : image encodée, vide : logo généré à partir du nom
    std::string stationUuid;
    std::string stationTags;  // « JAZZ · SOUL · GROOVE »
    std::string logo;

    std::vector<int> spectrum;
    double stationAngle{0};   // bouton STATION, degrés, sens horaire
    // Aiguilles, calculées ici pour que 2D et 3D montrent les mêmes valeurs
    double vuLeftDb{-20};     // -20 à +3
    double vuRightDb{-20};
    double dialPosition{0};   // 0 à 1 sur la graduation
    std::vector<std::string> dialNames;   // quelques stations de la bande, réparties à intervalles égaux

    const ButtonView button(const std::string& name) const {
        const auto it = buttons.find(name);
        return it == buttons.end() ? ButtonView{} : it->second;
    }
    nlohmann::json toJson() const;
};

// « 1 234 » : milliers séparés par une espace
std::string formatCount(int value);

} // namespace webradio
