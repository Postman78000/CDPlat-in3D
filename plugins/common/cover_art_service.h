#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace cdpui {

// Pochettes : cache local puis Cover Art Archive, sur un thread dédié.
// Le résultat est le contenu du fichier image (PNG, JPEG ou WebP) ; une chaîne
// vide signifie qu'il n'y a pas de pochette. Le plugin web en fait une URI
// "data:" avec toDataUri(), le plugin natif le décode lui-même.
class CoverArtService {
public:
    using Callback = std::function<void(const std::string& imageBytes)>;

    explicit CoverArtService(Callback onCover);
    ~CoverArtService();
    CoverArtService(const CoverArtService&) = delete;
    CoverArtService& operator=(const CoverArtService&) = delete;

    // Seule la demande la plus récente est traitée
    void request(const std::string& releaseId, const std::string& artist, const std::string& album);
    void clear();
    void stop();

    // Cache d'une pochette ; `base` est le chemin sans extension. Une image WebP
    // est convertie en PNG, seul format alors conservé. Les deux fonctions
    // retournent le contenu utilisable, ou vide
    static std::string saveCover(const std::filesystem::path& base, const std::string& bytes);
    static std::string loadCachedCover(const std::filesystem::path& base);

    // "data:image/...;base64,..." ou vide si le format n'est pas reconnu
    static std::string toDataUri(const std::string& bytes);
    // Seuls les identifiants sûrs peuvent former un nom de fichier ou une URL
    static bool isValidReleaseId(const std::string& releaseId);

private:
    struct Request {
        std::string releaseId, artist, album;
        uint64_t generation{0};
    };

    void run();
    std::string resolve(const Request& request);
    bool isStale(uint64_t generation) const { return stopping_ || generation != generation_; }

    Callback onCover_;
    std::mutex mutex_;
    std::condition_variable wakeUp_;
    Request pending_;
    bool hasPending_{false};
    std::atomic<uint64_t> generation_{0};
    std::atomic<bool> stopping_{false};
    std::thread worker_;
};

} // namespace cdpui
