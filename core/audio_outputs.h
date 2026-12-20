#pragma once

// Choix de la sortie sonore : prise jack, DAC USB, DAC sur les GPIO (I2S) ou HDMI, mémorisé
// dans audio.conf (dossier des réglages). Lu au démarrage : un changement relance le programme.
// Sorties présentes connues avec ALSA seulement ; ailleurs, le système garde la main

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace cdp {

enum class OutputKind { Auto, Jack, Usb, Gpio, Hdmi };

inline constexpr OutputKind kOutputKinds[] = {OutputKind::Auto, OutputKind::Jack, OutputKind::Usb,
                                              OutputKind::Gpio, OutputKind::Hdmi};

// Nom écrit dans audio.conf : « auto », « jack », « usb », « gpio », « hdmi »
const char* outputId(OutputKind kind);
std::optional<OutputKind> parseOutput(const std::string& id);

std::filesystem::path audioConfFile();
// Vide : aucun choix enregistré (premier lancement) ou fichier illisible
std::optional<OutputKind> loadOutputChoice(const std::filesystem::path& file);
// Écrit en entier avant de remplacer l'ancien : l'appareil s'éteint en coupant le courant
bool saveOutputChoice(const std::filesystem::path& file, OutputKind kind);

// Une voie de lecture d'une carte son
struct SoundCard {
    std::string id;         // « Headphones », « vc4hdmi0 », « sndrpihifiberry »…
    std::string name;       // nom de la carte et de la voie
    std::string driver;
    int device{0};
    bool connected{true};   // HDMI : un écran est branché sur la prise
};

// Vide : voie qui n'est pas une sortie à proposer (boucle logicielle…)
std::optional<OutputKind> classifyCard(const SoundCard& card);

// Périphériques ALSA de la sortie demandée, par préférence ; vide : absente, ou Auto
std::vector<std::string> outputDevices(OutputKind kind, const std::vector<SoundCard>& cards);

// « hw:x » d'un périphérique « plughw:x,0 » ou « default:CARD=x » ; vide : pas une carte
std::string mixerCard(const std::string& device);

// Cartes présentes ; vide sans ALSA
std::vector<SoundCard> listSoundCards();

// À essayer dans l'ordre pour le périphérique « default » avec ce choix ; finit par « default ».
// Sortie absente : comme Auto (DAC USB reconnu, sinon défaut du système)
std::vector<std::string> playbackDevices(OutputKind kind);
// Avec le choix enregistré, lu une fois au démarrage
std::vector<std::string> playbackDevices();

} // namespace cdp
