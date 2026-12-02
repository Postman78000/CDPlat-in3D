#pragma once

// Lecture de fichier « pilotable » pour les tests : contenu en mémoire, lecture ou
// ouverture qui ne reviennent pas tant que le test ne les libère (partage réseau perdu)

#include "usb/io/buffered_reader.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace usbtest {

struct Gate {
    std::mutex mutex;
    std::condition_variable changed;
    bool readBlocked{false};
    bool openBlocked{false};
    int64_t failAt{-1};              // lecture en erreur à partir de cette position
    std::atomic<int> reads{0};
    std::atomic<int> seeks{0};
    std::atomic<int> opens{0};
    std::atomic<bool> closed{false};
    std::atomic<bool> inBlockedRead{false};

    void blockReads(bool value) {
        std::lock_guard<std::mutex> lock(mutex);
        readBlocked = value;
        changed.notify_all();
    }
    void blockOpen(bool value) {
        std::lock_guard<std::mutex> lock(mutex);
        openBlocked = value;
        changed.notify_all();
    }
    // Libère tout (fin du test : les fils abandonnés se terminent)
    void releaseAll() {
        std::lock_guard<std::mutex> lock(mutex);
        readBlocked = false;
        openBlocked = false;
        changed.notify_all();
    }
};

class GateBackend : public cdpusb::IFileBackend {
public:
    GateBackend(std::shared_ptr<Gate> gate, std::shared_ptr<const std::vector<uint8_t>> data)
        : gate_(std::move(gate)), data_(std::move(data)) {}
    ~GateBackend() override { gate_->closed = true; }

    bool open(int64_t& size) override {
        ++gate_->opens;
        std::unique_lock<std::mutex> lock(gate_->mutex);
        gate_->changed.wait(lock, [&] { return !gate_->openBlocked; });
        size = static_cast<int64_t>(data_->size());
        return true;
    }

    int64_t read(uint8_t* buffer, size_t count) override {
        ++gate_->reads;
        {
            std::unique_lock<std::mutex> lock(gate_->mutex);
            gate_->inBlockedRead = gate_->readBlocked;
            gate_->changed.wait(lock, [&] { return !gate_->readBlocked; });
            gate_->inBlockedRead = false;
            if (gate_->failAt >= 0 && static_cast<int64_t>(position_) >= gate_->failAt) {
                return -1;
            }
        }
        if (position_ >= data_->size()) {
            return 0;
        }
        const size_t take = std::min(count, data_->size() - position_);
        std::memcpy(buffer, data_->data() + position_, take);
        position_ += take;
        return static_cast<int64_t>(take);
    }

    bool seek(int64_t position) override {
        ++gate_->seeks;
        position_ = static_cast<size_t>(std::max<int64_t>(0, position));
        return true;
    }

    void close() override { gate_->closed = true; }

private:
    std::shared_ptr<Gate> gate_;
    std::shared_ptr<const std::vector<uint8_t>> data_;
    size_t position_{0};
};

inline std::shared_ptr<std::vector<uint8_t>> patternBytes(size_t size) {
    auto data = std::make_shared<std::vector<uint8_t>>(size);
    uint32_t state = 12345;
    for (size_t i = 0; i < size; ++i) {
        state = state * 1664525u + 1013904223u;
        (*data)[i] = static_cast<uint8_t>(state >> 24);
    }
    return data;
}

template <typename Condition>
bool waitUntil(Condition condition, int timeoutMs = 5000) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < end) {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return condition();
}

inline double secondsSince(std::chrono::steady_clock::time_point begin) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
}

} // namespace usbtest
