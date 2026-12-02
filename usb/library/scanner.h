#pragma once

// LibraryScanner (§4.3) : parcourt une clé en tâche de fond, lit les étiquettes,
// résout les métadonnées et alimente le Store. Progressif : un lot est publié
// dès qu'un dossier d'album est lu. Une clé déjà connue n'est relue que pour les
// fichiers dont la taille ou la date de modification ont changé

#include "metadata.h"
#include "usb/store/store.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace cdpusb {

struct ScanOptions {
    std::string keyId;
    std::string keyLabel;                // repli de l'album pour une piste à la racine
    std::filesystem::path root;
    std::string firstDir;                // dossier relatif parcouru en premier (EF-SRC-09)
    int workers{kDefaultWorkers};        // lectures d'étiquettes simultanées
    int maxDepth{kMaxDepth};

    static constexpr int kDefaultWorkers = 3;   // 2 à 4 (§3.4)
    static constexpr int kMaxDepth = 8;         // EF-SRC-10
};

struct ScanStats {
    size_t folders{0};
    size_t files{0};         // fichiers audio vus
    size_t tagReads{0};      // fichiers dont les étiquettes ont été lues
    size_t reused{0};        // fichiers inchangés repris de l'index
    size_t removed{0};       // fichiers disparus
    size_t skipped{0};       // dossiers ignorés : trop profonds, hors de la racine, déjà vus
    bool cancelled{false};
    bool failed{false};      // la racine n'a pas pu être lue
};

struct ScanCallbacks {
    // État complet des pistes d'un dossier d'album, publié à chaque dossier lu.
    // Il remplace les lots précédents pour ces chemins. Appelé par le fil du scan
    std::function<void(const std::vector<IndexedTrack>&)> onTracks;
    std::function<void(const std::vector<std::string>&)> onRemoved;
    // Après chaque dossier : nombre de fichiers audio vus (« LECTURE CLÉ… n PISTES »)
    std::function<void(size_t files)> onProgress;
    std::function<void(const ScanStats&)> onFinished;
};

class LibraryScanner {
public:
    // `store` peut être nul (scan sans cache)
    explicit LibraryScanner(Store* store);
    ~LibraryScanner();
    LibraryScanner(const LibraryScanner&) = delete;
    LibraryScanner& operator=(const LibraryScanner&) = delete;

    // Lance le scan dans un fil. Un scan en cours est d'abord arrêté (stop)
    void start(ScanOptions options, ScanCallbacks callbacks);
    // Demande l'arrêt ; rapide, sans attente
    void cancel();
    bool running() const;
    // Attend la fin du scan, au plus `timeoutMs` (0 : sans limite). false : toujours en cours
    bool wait(int timeoutMs = 0);
    // Arrête le scan sans jamais attendre plus de `timeoutMs` : si une lecture sur un
    // partage perdu ne revient pas, le fil du scan est abandonné (il ne rappellera plus
    // rien et ne touchera plus au Store). true : arrêt propre (§3.4, EF-SRC-04)
    bool stop(int timeoutMs = kStopWaitMs);
    ScanStats stats() const;

    // Scan dans le fil appelant (outils et tests)
    ScanStats run(const ScanOptions& options, const ScanCallbacks& callbacks);

    static constexpr int kStopWaitMs = 300;

private:
    // Tout ce que le fil du scan touche : il peut survivre au LibraryScanner
    struct Job {
        ScanOptions options;
        ScanCallbacks callbacks;
        std::atomic<bool> cancel{false};
        std::atomic<bool> abandoned{false};
        std::atomic<bool> running{true};
        mutable std::mutex mutex;
        ScanStats stats;
        std::thread thread;       // joint si le scan se termine, abandonné sinon
    };

    Store* store_;
    std::shared_ptr<Job> job_;
    std::atomic<bool> cancel_{false};     // scan dans le fil appelant
};

} // namespace cdpusb
