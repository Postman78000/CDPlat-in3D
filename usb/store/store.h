#pragma once

// Store (§3.1, EF-SRC-11, EF-PLY-11) : base SQLite du lecteur USB. Elle contient
// l'index de chaque clé (reconstructible) et la reprise de lecture (à conserver).
// Les méthodes bloquent sur des entrées/sorties : jamais depuis le fil de rendu
// ni depuis le fil audio. Elles sont utilisables depuis plusieurs fils

#include "usb/library/metadata.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

struct sqlite3;

namespace cdp {
class UserDb;
}

namespace cdpusb {

enum class TrackStatus : int {
    Ok = 0,
    Unreadable = 1     // « ILLISIBLE » (EF-FMT-01) ; le décodeur AAC absent n'est pas mémorisé
};

// Une ligne de l'index : l'état du fichier au dernier scan, ses étiquettes brutes
// et leur résolution
struct IndexedTrack {
    std::string relPath;
    int64_t size{0};
    int64_t mtime{0};          // heure de modification, en unités du système de fichiers
    TrackStatus status{TrackStatus::Ok};
    RawTags raw;
    ResolvedTrack meta;
};

enum class ScopeKind : int { Key = 0, Artist = 1, Album = 2, Folder = 3 };

// Reprise de lecture d'une clé (EF-PLY-11)
struct ResumeState {
    std::string trackPath;     // chemin relatif de la piste en cours
    double position{0};        // secondes
    ScopeKind scopeKind{ScopeKind::Key};
    std::string scopeValue;    // artiste, clé d'album ou dossier relatif ; vide pour la clé
    int shuffle{0};            // ShuffleMode
    int repeat{0};             // RepeatMode
    int replayGain{0};         // ReplayGainMode
    uint64_t seed{0};
    int volume{50};
    uint32_t orderPos{0};      // position de la piste en cours dans `order`
    uint32_t scopeSize{0};
    std::vector<uint32_t> order;   // ordre en cours : indices dans la portée
};

// Tâche d'enrichissement d'un album (cache persistant des pochettes et des informations) :
// identifiée par `coverKey(artiste, album)`, elle survit aux redémarrages
struct CoverJob {
    enum State : int { Pending = 0, Found = 1, None = 2 };
    std::string id;               // sha1(artiste normalisé|album normalisé)
    std::string artist;
    std::string album;
    int year{0};
    int trackCount{0};
    std::vector<std::string> titles;
    int state{Pending};
    std::string cacheName;        // pochette trouvée : nom de base du cache (« cover_rg-… »)
    std::string mbTitle;          // informations de MusicBrainz, vides si inconnues
    int mbYear{0};
};

struct CoverJobCounts {
    size_t total{0};
    size_t done{0};               // trouvés ou sans résultat
};

class Store {
public:
    // Ouvre ou crée la base unique de l'utilisateur (domaine « usb », issue #26). Une base
    // illisible est mise de côté (suffixe « .corrompue ») et recréée ; un schéma ancien est
    // converti en gardant les reprises, après une copie de sauvegarde. `legacy` : ancien
    // `usb.db` du dossier de cache, recopié si `file` n'existe pas encore. nullptr : impossible,
    // `error` explique pourquoi
    static std::unique_ptr<Store> open(const std::filesystem::path& file, std::string& error,
                                       const std::filesystem::path& legacy = {});
    ~Store();
    Store(const Store&) = delete;
    Store& operator=(const Store&) = delete;

    // La base a été recréée à l'ouverture (illisible ou schéma incompatible)
    bool recreated() const { return recreated_; }
    // Le schéma a été converti à l'ouverture
    bool migrated() const { return migrated_; }
    // Les données viennent d'une version plus récente du programme : elles se lisent, mais
    // aucune écriture n'est faite
    bool readOnly() const { return readOnly_; }
    // La base unique, pour les imports de l'ancien fichier et le journal des imports
    cdp::UserDb& userDb() { return *userDb_; }

    // ------------------------------------------------ index
    std::vector<IndexedTrack> loadKey(const std::string& keyId);
    // Écrit ou remplace ces lignes en une transaction
    bool upsertTracks(const std::string& keyId, const std::vector<IndexedTrack>& tracks);
    bool removeTracks(const std::string& keyId, const std::vector<std::string>& relPaths);
    bool setStatus(const std::string& keyId, const std::string& relPath, TrackStatus status);
    // Index et reprise de la clé (EF-SRC-15)
    bool removeKey(const std::string& keyId);

    // ------------------------------------------------ reprise
    // `withOrder` faux : l'ordre déjà écrit est conservé (il est lourd et ne change
    // qu'à la construction de la file)
    bool saveResume(const std::string& keyId, const ResumeState& state, bool withOrder = true);
    std::optional<ResumeState> loadResume(const std::string& keyId);
    bool clearResume(const std::string& keyId);

    // Valeurs diverses (dernier volume utilisé sans clé…)
    bool setMeta(const std::string& key, const std::string& value);
    std::string meta(const std::string& key);

    // Dernière clé utilisée (EF-SRC-03)
    bool setLastKey(const std::string& keyId);
    std::string lastKey();

    // ------------------------------------------------ pochettes introuvables (EF-COV-06)
    // Cache négatif : la recherche d'un album sans résultat n'est pas refaite avant
    // `untilEpochSeconds`. Un échec dû au réseau n'y est jamais inscrit
    bool setCoverMiss(const std::string& key, int64_t untilEpochSeconds);
    bool coverMissActive(const std::string& key, int64_t nowEpochSeconds);
    bool clearCoverMiss(const std::string& key);

    // ------------------------------------------------ enrichissement des pochettes
    // Ajoute les tâches inconnues ; une tâche déjà connue garde son état. Renvoie le nombre
    // de tâches nouvelles
    size_t addCoverJobs(const std::vector<CoverJob>& jobs);
    // Tâches à faire, les plus anciennes d'abord (`limit` 0 : toutes)
    std::vector<CoverJob> pendingCoverJobs(size_t limit = 0);
    // Clôt une tâche : trouvée (avec ses informations) ou sans résultat
    bool finishCoverJob(const std::string& id, int state, const std::string& cacheName = {},
                        const std::string& mbTitle = {}, int mbYear = 0);
    // Remet une tâche à faire (le réseau a manqué, ou la pochette a disparu du cache)
    bool reopenCoverJob(const std::string& id);
    std::optional<CoverJob> coverJob(const std::string& id);
    CoverJobCounts coverJobCounts();

    // Version du domaine « usb » dans la base unique
    static constexpr int kSchemaVersion = 3;

private:
    Store() = default;
    bool createSchema(std::string& error);
    bool migrate(int fromVersion, std::string& error);
    int legacyVersion();
    bool exec(const char* sql);
    void close();

    std::mutex mutex_;
    std::unique_ptr<cdp::UserDb> userDb_;
    sqlite3* db_{nullptr};                 // connexion de userDb_
    bool recreated_{false};
    bool migrated_{false};
    bool readOnly_{false};
};

} // namespace cdpusb
