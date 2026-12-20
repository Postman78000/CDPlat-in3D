#pragma once

// Wi-Fi par wpa_supplicant (image Raspberry) : réseaux détectés, clé, connexion. Sur un ordinateur,
// où un autre programme tient le réseau, l'interface de commande est absente : rien n'est proposé.
// La clé saisie n'est écrite que dans wifi.conf (dossier des réglages), jamais au journal

#include <filesystem>
#include <string>
#include <vector>

namespace cdp::wifi {

enum class Security { Open, Wpa2, Wpa3, Unsupported };

struct Network {
    std::string ssid;       // octets du nom
    int signal{-100};       // dBm
    Security security{Security::Open};
};

struct Status {
    bool connected{false};
    std::string ssid;
};

constexpr size_t kMinKey = 8;
constexpr size_t kMaxKey = 63;

// Lecture des sorties de wpa_cli
std::string decodeText(const std::string& escaped);
// Un réseau par nom, le plus fort d'abord ; réseaux cachés écartés
std::vector<Network> parseScan(const std::string& output);
Status parseStatus(const std::string& output);

// Bloc « network » ajouté à `conf`, devant les autres en priorité ; remplace celui du même nom
std::string addNetwork(const std::string& conf, const Network& network, const std::string& key);

// Vrai si un câble réseau est branché et actif ; `interfaces` : /sys/class/net
bool wired(const std::filesystem::path& interfaces);
// Commande de wpa_supplicant présente et pas de câble réseau
bool available();
void startScan();
std::vector<Network> scanResults();
Status status();
// Qualité de la liaison : -1 pas de Wi-Fi sur cet appareil, 0 pas connecté, 1 à 3
int linkLevel();
// Niveau 1 à 3 d'un signal en dBm
int signalBars(int signal);

std::filesystem::path confFile();
// Enregistre le réseau et le fait prendre en compte. `previous` reçoit l'ancien contenu
bool connect(const Network& network, const std::string& key, std::string& previous);
// Échec de la connexion : l'ancien réglage est rétabli
void restore(const std::string& previous);

} // namespace cdp::wifi
