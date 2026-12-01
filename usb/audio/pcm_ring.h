#pragma once

// File de son stéréo sans verrou : un seul producteur (le fil de décodage), un
// seul consommateur (le fil audio). Les positions comptent les trames depuis le
// début et ne reviennent jamais en arrière

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace cdpusb {

class PcmRing {
public:
    explicit PcmRing(size_t frames) : data_(frames * 2), capacity_(frames) {}

    size_t capacity() const { return capacity_; }

    // ------------------------------------------------ producteur
    size_t writable() const {
        return capacity_ - static_cast<size_t>(written_.load(std::memory_order_relaxed) -
                                               read_.load(std::memory_order_acquire));
    }

    size_t write(const float* frames, size_t count) {
        const uint64_t at = written_.load(std::memory_order_relaxed);
        count = std::min(count, writable());
        size_t done = 0;
        while (done < count) {
            const size_t index = static_cast<size_t>((at + done) % capacity_);
            const size_t chunk = std::min(count - done, capacity_ - index);
            std::memcpy(&data_[index * 2], frames + done * 2, chunk * 2 * sizeof(float));
            done += chunk;
        }
        written_.store(at + count, std::memory_order_release);
        return count;
    }

    // Abandonne tout ce qui n'est pas encore lu ; le consommateur s'en
    // aperçoit à sa prochaine lecture
    void discard() {
        discardTo_.store(written_.load(std::memory_order_relaxed), std::memory_order_release);
    }

    // ------------------------------------------------ consommateur
    void applyDiscard() noexcept {
        const uint64_t to = discardTo_.load(std::memory_order_acquire);
        if (to > read_.load(std::memory_order_relaxed)) {
            read_.store(to, std::memory_order_release);
        }
    }

    size_t read(float* frames, size_t count) noexcept {
        const uint64_t at = read_.load(std::memory_order_relaxed);
        count = std::min(
            count, static_cast<size_t>(written_.load(std::memory_order_acquire) - at));
        size_t done = 0;
        while (done < count) {
            const size_t index = static_cast<size_t>((at + done) % capacity_);
            const size_t chunk = std::min(count - done, capacity_ - index);
            std::memcpy(frames + done * 2, &data_[index * 2], chunk * 2 * sizeof(float));
            done += chunk;
        }
        read_.store(at + count, std::memory_order_release);
        return count;
    }

    // ------------------------------------------------ les deux
    uint64_t writtenFrames() const { return written_.load(std::memory_order_acquire); }
    // Trames sorties de la file, abandons compris
    uint64_t readFrames() const {
        return std::max(read_.load(std::memory_order_acquire),
                        discardTo_.load(std::memory_order_acquire));
    }
    size_t buffered() const {
        const uint64_t read = readFrames();
        const uint64_t written = writtenFrames();
        return written > read ? static_cast<size_t>(written - read) : 0;
    }

    // Uniquement quand aucun consommateur n'est actif (sortie fermée)
    void reset() {
        written_ = 0;
        read_ = 0;
        discardTo_ = 0;
    }

private:
    std::vector<float> data_;
    size_t capacity_;
    std::atomic<uint64_t> written_{0};
    std::atomic<uint64_t> read_{0};
    std::atomic<uint64_t> discardTo_{0};
};

} // namespace cdpusb
