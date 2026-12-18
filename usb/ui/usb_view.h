#pragma once

// Modèle de vue du lecteur USB : tout ce que les façades (3D et 2D) affichent. Il ne
// dépend pas de la façade : chacune y prend ce qu'elle montre

#include "core/transport_leds.h"
#include "usb/sources/usb_key.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cdpusb {

enum class Screen {
    Standby,        // veille : tout est éteint
    NoKey,          // « INSÉRER UNE CLÉ »
    Scanning,       // « LECTURE CLÉ… »
    Resume,         // « REPRENDRE : titre · 2:34 »
    Stopped,        // à l'arrêt, avec la clé prête
    Playing,        // lecture ou pause
    Navigation,     // Artistes / Albums / Pistes / Dossiers
    SourceSelect,   // choix de la clé
    Error,          // message court et détail
    SourceMenu,     // RENOMMER / RETIRER, sur une clé virtuelle (P16)
    Rename,         // saisie du nouveau nom au clavier
    Contact,        // saisie de l'adresse e-mail de contact (pochettes en ligne)
    DecoderHelp,    // popup : aucun décodeur AAC (EF-FMT-12)
    Bluetooth,      // choix de la sortie Bluetooth (bibliothèque commune)
    Carousel        // carrousel des pochettes (issue #25)
};

// Voyant d'activité du panneau (EF-UI-01)
enum class LedState { Off, Blink, Steady, Error };

struct ButtonView {
    bool pressed{false};
    bool on{false};         // témoin allumé (modes, Bluetooth)
    bool enabled{true};
};

struct SourceEntryView {
    std::string label;
    UsbKey::Kind kind{UsbKey::Kind::Physical};
    bool online{true};
    bool add{false};        // « + AJOUTER UN DOSSIER… »
};

// Piste à venir dans la file de lecture (liste « À SUIVRE »)
// Ligne de la liste des pistes (toute la file, piste en cours comprise)
struct UpcomingView {
    int number{0};                  // numéro dans la portée
    std::string title;
    double duration{0};             // secondes ; 0 : inconnue
    bool current{false};            // piste en cours : mise en surbrillance
};

// Image de pochette décodée (RGBA, alpha non prémultiplié)
struct CoverImage {
    int width{0};
    int height{0};
    std::vector<uint8_t> rgba;
};

// Pochette du carrousel (issue #25). Sans image : le CD vierge (blank_cd.h) portant l'artiste et
// l'album. `artRevision` change avec l'image
struct CarouselItemView {
    int offset{0};                  // position par rapport au centre
    std::string albumKey;
    std::string artist;
    std::string album;
    std::shared_ptr<const CoverImage> art;
    uint64_t artRevision{0};
};

struct CarouselView {
    bool open{false};
    int position{0};                // album central, dans toute la liste
    int count{0};
    std::vector<CarouselItemView> items;   // au plus kCarouselSide de chaque côté, de gauche à droite
};

struct UsbView {
    bool power{false};
    Screen screen{Screen::Standby};
    LedState led{LedState::Off};

    // Clé insérée
    bool hasKey{false};
    std::string keyId;              // identité de la clé : un renommage ne la change pas
    std::string keyName;
    UsbKey::Kind keyKind{UsbKey::Kind::Physical};
    bool keyOnline{true};

    // Scan et bibliothèque
    bool scanning{false};
    size_t trackCount{0};
    size_t albumCount{0};
    double totalSeconds{0};         // durée de la portée
    std::string scopeArtist;        // artiste de l'album, à l'arrêt

    // Lecture
    bool paused{false};
    // État réel du lecteur pour les voyants de transport (core/transport_leds.h)
    cdp::TransportState transport{cdp::TransportState::Stopped};
    int number{0};                  // numéro de la piste dans la portée
    int total{0};
    double position{0};
    double duration{0};
    std::string artist;
    std::string title;
    std::string album;
    std::string format;             // « FLAC 24/96 »
    int shuffle{0};                 // 0 arrêté, 1 pistes, 2 albums
    int repeat{0};                  // 0 arrêtée, 1 piste, 2 portée
    std::string replayGain;         // « AUTO », « PISTE », « ALBUM », « OFF »
    std::vector<UpcomingView> upcoming;   // toutes les pistes de la file, dans l'ordre de lecture ; la piste en cours est marquée
    int queueScroll{0};                   // première ligne affichée de la liste (molette, doigt)

    // Reprise proposée (EF-PLY-12)
    std::string resumeTitle;
    double resumePosition{0};

    // Navigation (EF-PLY-01 à 03)
    std::string navLevel;           // ARTISTES, ALBUMS, PISTES, DOSSIERS
    std::vector<std::string> navEntries;   // fenêtre autour de la sélection
    int navSelected{0};             // indice dans navEntries
    int navPosition{0};             // « 12/48 »
    int navCount{0};
    std::string navTyped;           // lettres tapées (saisie rapide)

    // Choix de la source (EF-UI-05)
    std::vector<SourceEntryView> sources;
    int sourceSelected{0};

    // Choix de la sortie Bluetooth : enceintes (« Annuler » en dernier) ; recherche en cours : vide
    std::vector<std::string> btEntries;
    int btSelected{0};
    bool btLoading{false};

    // Sous-menu d'une clé virtuelle et saisie de son nom
    std::vector<std::string> menuEntries;
    int menuSelected{0};
    std::string menuKeyName;
    std::string renameText;
    // Saisie de l'adresse de contact : textes, adresse tapée, et vrai si la dernière validation l'a refusée
    std::string contactTitle, contactMessage, contactInvalid, contactText;
    bool contactRefused{false};
    // Popup du décodeur AAC : titre puis lignes
    std::vector<std::string> helpLines;
    bool helpNotice{false};         // un avis (adresse de contact), non une erreur : pas de rouge

    // Erreur (§9.3)
    std::string errorTitle;
    std::string errorDetail;

    // Volume (§9.7)
    int volume{50};
    bool muted{false};
    bool volumeShown{false};        // « VOLUME 42 » pendant le réglage puis 2 s

    std::map<std::string, ButtonView> buttons;
    std::vector<int> spectrum;
    double levelLeft{-120}, levelRight{-120};      // dBFS
    bool bluetooth{false};          // le son sort en Bluetooth

    // Pochette de l'album en cours ; `coverRevision` change avec l'image
    std::shared_ptr<const CoverImage> cover;
    uint64_t coverRevision{0};
    CarouselView carousel;

    // Enrichissement de la bibliothèque (issue #24) : albums traités sur le total connu
    size_t coverJobsDone{0};
    size_t coverJobsTotal{0};

    const ButtonView button(const std::string& name) const {
        const auto it = buttons.find(name);
        return it == buttons.end() ? ButtonView{} : it->second;
    }
    nlohmann::json toJson() const;
};

// « 2:34 », « 1:02:03 »
std::string formatClock(double seconds);

} // namespace cdpusb
