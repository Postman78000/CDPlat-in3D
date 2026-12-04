#pragma once

// Type de liaison réseau et qualité du Wi-Fi (§3.7)

#include <string>

namespace webradio {

enum class LinkType { Offline, Ethernet, Wifi };

struct NetworkInfo {
    LinkType type{LinkType::Offline};
    int wifiPercent{-1};   // -1 : inconnue

    bool online() const { return type != LinkType::Offline; }
};

NetworkInfo queryNetwork();

std::string linkName(LinkType type);   // texte de tuner.afficheur.reseau.* ou tuner.afficheur.hors_ligne

// Barres de l'indicateur (0 à 4). `quality` : qualité de réception 0..1, utilisée
// à défaut d'information sur la liaison
int networkBars(const NetworkInfo& info, double quality);

// Qualité de réception q (0..1). `bufferS` : secondes en tampon ; `rateRatio` :
// débit reçu / débit du flux ; `underruns` : sous-alimentations sur 60 s
double receptionQuality(bool playing, double bufferS, double rateRatio, int underruns);

// Linux : qualité d'après le contenu de /proc/net/wireless ; -1 si aucune
int parseProcWireless(const std::string& content, std::string& interfaceName);

} // namespace webradio
