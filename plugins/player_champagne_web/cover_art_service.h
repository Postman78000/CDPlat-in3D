#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace cdpui {

// Pochettes : cache local puis Cover Art Archive, sur un thread dédié.
// Le résultat est une URI "data:" (chaîne vide : pas de pochette).
class CoverArtService {
public:
    using Callback = std::function<void(const std::string& dataUri)>;

    explicit CoverArtService(Callback onCover);
    ~CoverArtService();
    CoverArtService(const CoverArtService&) = delete;
    CoverArtService& operator=(const CoverArtService&) = delete;

    // Seule la demande la plus récente est traitée
    void request(const std::string& releaseId, const std::string& artist, const std::string& album);
    void clear();
    void stop();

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
