#include "request_gate.h"

#include <mutex>
#include <thread>

namespace cdp {

namespace {
std::mutex gateMutex;
std::chrono::steady_clock::time_point nextSlot;
std::chrono::milliseconds interval = RequestGate::kInterval;
} // namespace

RequestGate& RequestGate::instance() {
    static RequestGate gate;
    return gate;
}

bool RequestGate::acquire(const std::atomic<bool>* cancel) {
    // Le verrou reste pris pendant l'attente : les demandeurs passent un à un, dans l'ordre
    std::lock_guard<std::mutex> lock(gateMutex);
    while (std::chrono::steady_clock::now() < nextSlot) {
        if (cancel && cancel->load()) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    if (cancel && cancel->load()) {
        return false;
    }
    nextSlot = std::chrono::steady_clock::now() + interval;
    granted_.fetch_add(1);
    return true;
}

void RequestGate::setIntervalForTesting(std::chrono::milliseconds value) {
    std::lock_guard<std::mutex> lock(gateMutex);
    interval = value;
    nextSlot = {};
}

} // namespace cdp
