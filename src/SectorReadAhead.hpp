#pragma once

// Lecture anticipée des secteurs audio. Un lecteur de CD peut rester plusieurs
// centaines de millisecondes sans répondre (accélération du disque, relecture) :
// un thread lit par blocs avec quelques secondes d'avance, pour que la sortie
// audio ne manque pas de données pendant ces attentes.

#include "CDToc.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

class SectorReadAhead {
public:
    // Lit « count » secteurs à partir de « lsn » ; retourne le nombre lu, ou -1
    using ReadFunction = std::function<int(void* buffer, cdp_lsn_t lsn, int count)>;

    struct Settings {
        int capacitySectors{300};  // 4 s d'avance au maximum
        int prebufferSectors{75};  // 1 s réunie avant de commencer
        int blockSectors{20};
    };

    SectorReadAhead(ReadFunction read, cdp_lsn_t first, cdp_lsn_t last)
        : SectorReadAhead(std::move(read), first, last, Settings()) {}

    // Peut lever std::system_error si le thread ne peut pas être créé
    SectorReadAhead(ReadFunction read, cdp_lsn_t first, cdp_lsn_t last, Settings settings)
        : read_(std::move(read)), next_(first), last_(last), settings_(settings) {
        thread_ = std::thread(&SectorReadAhead::run, this);
    }

    // Attend la fin de la lecture en cours : le lecteur est libre ensuite
    ~SectorReadAhead() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closing_ = true;
        }
        changed_.notify_all();
        thread_.join();
    }

    SectorReadAhead(const SectorReadAhead&) = delete;
    SectorReadAhead& operator=(const SectorReadAhead&) = delete;

    // Copie le secteur suivant (kCdSectorBytes octets). Retourne false à la fin
    // de la plage, après une erreur de lecture ou si « cancel » passe à true.
    bool pop(void* sector, const std::atomic<bool>& cancel) {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            if (cancel.load()) {
                return false;
            }
            if (!primed_ &&
                (finished_ || queue_.size() >= static_cast<size_t>(settings_.prebufferSectors))) {
                primed_ = true;
            }
            if (primed_ && !queue_.empty()) {
                break;
            }
            if (finished_) {
                return false;
            }
            // Délai court : « cancel » est modifié sans notification
            changed_.wait_for(lock, std::chrono::milliseconds(20));
        }
        std::memcpy(sector, queue_.front().data(), kCdSectorBytes);
        queue_.pop_front();
        lock.unlock();
        changed_.notify_all();
        return true;
    }

    bool failed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return failed_;
    }

    // Premier secteur illisible, valable si failed()
    cdp_lsn_t failedSector() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return failedSector_;
    }

private:
    void run() {
        std::vector<unsigned char> block(static_cast<size_t>(settings_.blockSectors) *
                                         kCdSectorBytes);
        cdp_lsn_t lsn = next_;
        while (lsn <= last_) {
            const int wanted = static_cast<int>(
                std::min<cdp_lsn_t>(settings_.blockSectors, last_ - lsn + 1));
            {
                std::unique_lock<std::mutex> lock(mutex_);
                changed_.wait(lock, [this, wanted] {
                    return closing_ || queue_.size() + static_cast<size_t>(wanted) <=
                                           static_cast<size_t>(settings_.capacitySectors);
                });
                if (closing_) {
                    return;
                }
            }

            // Lecture hors verrou : la file reste consommable pendant l'attente
            int count = read_(block.data(), lsn, wanted);
            if (count <= 0) {
                // Bloc refusé : un secteur à la fois, pour aller jusqu'au défaut
                count = read_(block.data(), lsn, 1);
            }

            std::lock_guard<std::mutex> lock(mutex_);
            if (count <= 0) {
                failed_ = true;
                failedSector_ = lsn;
                break;
            }
            count = std::min(count, wanted);
            for (int i = 0; i < count; ++i) {
                const unsigned char* data = block.data() + static_cast<size_t>(i) * kCdSectorBytes;
                queue_.emplace_back(data, data + kCdSectorBytes);
            }
            lsn += count;
            changed_.notify_all();
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            finished_ = true;
        }
        changed_.notify_all();
    }

    const ReadFunction read_;
    const cdp_lsn_t next_;
    const cdp_lsn_t last_;
    const Settings settings_;

    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<std::vector<unsigned char>> queue_;
    bool primed_{false};
    bool finished_{false};
    bool failed_{false};
    bool closing_{false};
    cdp_lsn_t failedSector_{0};
    std::thread thread_;
};
