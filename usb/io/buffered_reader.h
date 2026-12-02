#pragma once

// Lecture de fichier par un fil d'entrées/sorties propre (§3.4, EF-SRC-04, EF-SRC-08).
//
// Une lecture sur un partage réseau perdu, ou sur une clé retirée, peut rester bloquée
// dans le système sans pouvoir être interrompue. Le fil de décodage ne lit donc jamais le
// fichier lui-même : un fil d'E/S lit en avance, par blocs, dans une file bornée, et le
// décodage reçoit ses octets avec un délai d'attente. Un fil d'E/S bloqué est abandonné
// (il s'arrête seul quand le système lui rend la main) : ni la fermeture du lecteur, ni
// le retrait d'une clé, ni la bascule ne l'attendent

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace cdpusb {

// Accès bloquant à un fichier. Remplaçable dans les tests (lecture qui ne revient pas)
class IFileBackend {
public:
    virtual ~IFileBackend() = default;
    virtual bool open(int64_t& size) = 0;               // false : impossible
    virtual int64_t read(uint8_t* buffer, size_t count) = 0;   // > 0 octets, 0 fin, < 0 erreur
    virtual bool seek(int64_t position) = 0;
    virtual void close() = 0;
};

std::unique_ptr<IFileBackend> makeFileBackend(const std::filesystem::path& file);

// Arrêt demandé de l'extérieur (retrait de clé, arrêt, fermeture) : toute attente d'une
// lecture se termine tout de suite
struct IoCancel {
    std::atomic<bool> cancelled{false};
};

struct IoPolicy {
    // Réseau (EF-SRC-08) : blocs de 256 Ko, 16 Mo d'avance, soit plus de 10 s du
    // format le plus lourd pris en charge. Local : blocs de 64 Ko, 4 Mo d'avance
    size_t blockBytes{64 * 1024};
    size_t prefetchBytes{4 * 1024 * 1024};
    int openTimeoutMs{10000};
    // Aucun octet reçu pendant ce délai alors que la file est vide : la lecture est
    // dite bloquée (« RÉSEAU INDISPONIBLE »)
    int stallTimeoutMs{2000};

    static IoPolicy local() { return {}; }
    static IoPolicy network() {
        IoPolicy policy;
        policy.blockBytes = 256 * 1024;
        policy.prefetchBytes = 16 * 1024 * 1024;
        return policy;
    }
};

class BufferedReader {
public:
    enum class Status { Ok, Eof, Stalled, Error };

    BufferedReader(std::unique_ptr<IFileBackend> backend, const IoPolicy& policy,
                   std::shared_ptr<IoCancel> cancel = nullptr);
    // Au plus kShutdownWaitMs : un fil d'E/S bloqué est abandonné
    ~BufferedReader();
    BufferedReader(const BufferedReader&) = delete;
    BufferedReader& operator=(const BufferedReader&) = delete;

    // Attend l'ouverture du fichier. false : échec, ou délai dépassé (`stalled()` le dit)
    bool open();
    int64_t size() const;

    // Lit 1 à `size` octets : ce qui est disponible, sans attendre davantage une fois
    // un octet obtenu. Attend au plus stallTimeoutMs un premier octet
    Status read(uint8_t* destination, int size, int& count);
    // Position du prochain octet lu. Ne bloque jamais sur le système : le fil d'E/S
    // se repositionne, et la lecture suivante attend ses octets
    int64_t seek(int64_t offset, int whence);
    int64_t position() const;

    // Le dernier échec était un délai dépassé, pas une erreur du fichier
    bool stalled() const;
    // Octets déjà lus en avance
    size_t buffered() const;

    static constexpr int kShutdownWaitMs = 250;

private:
    struct Core;
    std::shared_ptr<Core> core_;
};

} // namespace cdpusb
