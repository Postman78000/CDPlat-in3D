#pragma once

// Voyants des boutons de transport (Précédent, Lecture/Pause, Suivant, Arrêt), communs au
// lecteur CD, au tuner webradio et au lecteur de fichiers (cahier §0.1). Logique pure, sans
// dépendance graphique : chaque façade (3D, 2D, web) y lit le niveau de chaque voyant.
//
//   situation                 Précédent  Lecture/Pause        Suivant   Arrêt
//   arrêt / veille            éteint     éteint               éteint    éteint
//   connexion / chargement    éteint     éteint (*)           éteint    éteint
//   lecture                   éteint     allumé fixe          éteint    éteint
//   pause                     éteint     clignotant 1 Hz 50 % éteint    éteint
//   appui sur Préc/Suiv/Arrêt flash 200 ms puis éteint
//
// (*) Choix documenté : pendant la connexion d'une webradio ou la lecture de la table des
// matières d'un CD, Lecture/Pause reste éteint jusqu'à ce que le son démarre réellement.
//
// Le niveau est piloté par l'état réel du lecteur, pas par le clic : seul le flash des touches
// Précédent / Suivant / Arrêt naît de l'appui, parce qu'il le signale.

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace cdp {

enum class TransportState {
    Stopped,      // arrêt, veille, aucun disque, erreur
    Connecting,   // connexion d'un flux, lecture de la TOC, chargement : le son n'a pas démarré
    Playing,
    Paused
};

inline constexpr double kTransportBlinkPeriodMs = 1000.0;   // ~1 Hz
inline constexpr double kTransportBlinkOnMs = 500.0;        // 50 % allumé
inline constexpr double kTransportFlashMs = 200.0;

inline bool isTransportCommand(const std::string& command) {
    return command == "previous" || command == "play" || command == "next" || command == "stop";
}

// Phase d'allumage du clignotement : 1 pendant la première moitié de la période
inline float transportBlinkLevel(double nowMs) {
    const double phase = std::fmod(std::max(nowMs, 0.0), kTransportBlinkPeriodMs);
    return phase < kTransportBlinkOnMs ? 1.0f : 0.0f;
}

// Voyants de transport d'une façade. `press` se déclare à l'appui (front montant) ; `level`
// donne l'éclairage d'une commande à l'instant `nowMs`
class TransportLeds {
public:
    void press(const std::string& command, double nowMs) {
        if (command == "previous" || command == "next" || command == "stop") {
            flashAt_[command] = nowMs;
        }
    }

    // `powered` : l'appareil est sous tension ; `animated` (facultatif) passe à vrai si le niveau
    // change avec le temps, pour que la façade demande une nouvelle image
    float level(const std::string& command, TransportState state, bool powered, double nowMs,
                bool* animated = nullptr) const {
        if (!powered || !isTransportCommand(command)) {
            return 0.0f;
        }
        if (command == "play") {
            if (state == TransportState::Playing) {
                return 1.0f;
            }
            if (state == TransportState::Paused) {
                if (animated) {
                    *animated = true;
                }
                return transportBlinkLevel(nowMs);
            }
            return 0.0f;
        }
        const auto it = flashAt_.find(command);
        if (it != flashAt_.end() && nowMs >= it->second && nowMs - it->second < kTransportFlashMs) {
            if (animated) {
                *animated = true;
            }
            return 1.0f;
        }
        return 0.0f;
    }

    // Une touche « active » a un libellé plein ; une touche inactive le garde atténué (§0.2)
    bool active(const std::string& command, TransportState state, bool powered, double nowMs) const {
        return level(command, state, powered, nowMs) > 0.5f;
    }

    void reset() { flashAt_.clear(); }

private:
    std::map<std::string, double> flashAt_;
};

// Opacité du libellé d'une touche : nettement plus lumineux actif qu'au repos (§0.2)
inline constexpr float kLabelAlphaActive = 1.0f;
inline constexpr float kLabelAlphaInactive = 0.5f;
inline float labelAlpha(bool active) { return active ? kLabelAlphaActive : kLabelAlphaInactive; }

} // namespace cdp
