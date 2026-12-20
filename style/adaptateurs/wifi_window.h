#pragma once

// Fenêtre du Wi-Fi, tenue par l'hôte : réseaux détectés, saisie de la clé sur le clavier du style
// (masquée, l'œil la montre), puis connexion

#include "core/wifi.h"
#include "style/contrat/contract.h"

#include <chrono>

namespace cdpstyle {

class WifiWindow {
public:
    using Clock = std::chrono::steady_clock;

    void open(Clock::time_point now);
    void close();
    bool isOpen() const { return step_ != Step::Closed; }
    void tick(Clock::time_point now);       // fin de la recherche, suivi de la connexion
    Window window() const;
    void handle(const Command& command, Clock::time_point now);
    void key(const std::string& name, bool shift, Clock::time_point now);

private:
    enum class Step { Closed, Scanning, List, Key, Connecting };

    void scan(Clock::time_point now);
    void choose(int row, Clock::time_point now);
    void connect(Clock::time_point now);

    Step step_{Step::Closed};
    std::vector<cdp::wifi::Network> networks_;
    cdp::wifi::Network chosen_;
    cdp::wifi::Status status_;
    std::string key_;
    std::string previous_;          // réglage à rétablir si la connexion échoue
    std::string message_;
    int selected_{0};
    int page_{1};                   // clavier : 1 minuscules, 2 majuscules, 3 symboles
    bool shown_{false};             // clé affichée en clair
    Clock::time_point since_{};
    Clock::time_point polled_{};
};

} // namespace cdpstyle
