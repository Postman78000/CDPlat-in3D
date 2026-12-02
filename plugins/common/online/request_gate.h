#pragma once

// File unique des requêtes vers musicbrainz.org (EF-COV-05) : au plus une requête par
// seconde pour tout le programme, lecteur de CD et lecteur USB compris. Une recherche
// peut encore être en cours après une bascule : la limite est donc commune.

#include <atomic>
#include <chrono>

namespace cdp {

class RequestGate {
public:
    // Intervalle minimal entre deux requêtes : 1 s, avec une marge
    static constexpr std::chrono::milliseconds kInterval{1100};

    static RequestGate& instance();

    // Bloque jusqu'à ce qu'une requête soit permise, puis réserve la place suivante.
    // false : annulée pendant l'attente (la place n'est pas prise)
    bool acquire(const std::atomic<bool>* cancel = nullptr);

    // Pour les tests : un intervalle plus court, ou kInterval pour le rétablir
    void setIntervalForTesting(std::chrono::milliseconds interval);
    // Nombre de places accordées depuis le démarrage (tests)
    unsigned long granted() const { return granted_.load(); }

private:
    RequestGate() = default;

    struct State;
    std::atomic<unsigned long> granted_{0};
};

} // namespace cdp
