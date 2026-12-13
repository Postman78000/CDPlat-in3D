#pragma once

// CoverEnricher (issue #24) : enrichissement de toute la bibliothèque en tâche de fond. Chaque
// album d'une source devient une tâche persistante du Store (clé : coverKey(artiste, album)) ;
// les tâches à faire sont confiées au rang 2 du CoverService et closes à son résultat. Une
// tâche close n'est jamais redemandée : seules les nouveautés coûtent des requêtes. Les tâches
// non closes (arrêt du programme, réseau coupé, adresse de contact absente) reprennent au
// démarrage suivant. Utilisé depuis un seul fil (celui du contrôleur)

#include "cover_service.h"
#include "usb/store/store.h"

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace cdpusb {

class CoverEnricher {
public:
    // `store` peut être nul : rien n'est alors gardé ni demandé
    explicit CoverEnricher(Store* store);

    // Albums d'une source : les albums inconnus deviennent des tâches. Renvoie les demandes de
    // rang 2 à envoyer (tâches à faire pas encore demandées depuis le démarrage). Les albums
    // « Artiste inconnu » ou sans titre sont ignorés : aucune recherche n'est possible
    std::vector<CoverAlbum> add(const std::vector<CoverAlbum>& albums);
    // Tâches à faire gardées par le Store : reprise au démarrage ou après un retour du réseau
    std::vector<CoverAlbum> pending();
    // Résultat du service, quel que soit son rang : clôt la tâche s'il est définitif. Un
    // résultat passager (réseau, adresse absente) laisse la tâche à faire. true : tâche close
    bool settle(const CoverResult& result);
    // Les demandes déjà envoyées sont oubliées : le service a été recréé ou vidé
    void forgetRequests();

    size_t total() const { return total_; }
    size_t done() const { return done_; }
    // Une tâche est restée à faire faute de réseau : une nouvelle passe sera utile
    bool hadTransient() const { return transient_; }
    void clearTransient() { transient_ = false; }

private:
    CoverAlbum toAlbum(const CoverJob& job) const;
    void refreshCounts();

    Store* store_;
    std::unordered_set<std::string> requested_;   // identifiants déjà confiés au service
    size_t total_{0};
    size_t done_{0};
    bool transient_{false};
};

// Même travail sur un fil à lui : les accès au Store ne se font jamais sur le fil de rendu,
// qui fait tourner le contrôleur. Les demandes de rang 2 à envoyer sont rendues par `send`,
// appelé sur ce fil (l'appelant les met de côté et les confie au service sur son propre fil)
class AsyncEnricher {
public:
    using Send = std::function<void(std::vector<CoverAlbum>)>;
    AsyncEnricher(Store* store, Send send);
    ~AsyncEnricher();
    AsyncEnricher(const AsyncEnricher&) = delete;
    AsyncEnricher& operator=(const AsyncEnricher&) = delete;

    void add(std::vector<CoverAlbum> albums);
    // Tâches à faire du Store : reprise au démarrage
    void resume();
    // Le service a été recréé : tout ce qui était demandé est à redemander
    void restart();
    // Nouvelle passe si une tâche est restée à faire faute de réseau
    void retryTransient();
    void settle(CoverResult result);
    // Attend la fin des travaux en cours (tests)
    void flush();

    size_t total() const { return total_; }
    size_t done() const { return done_; }

private:
    void post(std::function<void(CoverEnricher&)> task);
    void run();
    void publish();

    CoverEnricher enricher_;
    Send send_;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::condition_variable idle_;
    std::deque<std::function<void(CoverEnricher&)>> tasks_;
    bool busy_{false};
    bool stopping_{false};
    std::atomic<size_t> total_{0};
    std::atomic<size_t> done_{0};
    std::thread worker_;
};

} // namespace cdpusb
