#include "key_tracker.h"

#include <set>

namespace cdpusb {

std::vector<DeviceEvent> KeyTracker::update(const std::vector<UsbKey>& present) {
    std::vector<DeviceEvent> events;
    std::map<std::string, UsbKey> now;
    for (const UsbKey& key : present) {
        if (!key.id.empty()) {
            now[key.id] = key;
        }
    }
    for (const auto& [id, key] : known_) {
        const auto found = now.find(id);
        if (found == now.end() || found->second.root != key.root) {
            events.push_back({DeviceEvent::Type::Removed, key});
        }
    }
    for (const auto& [id, key] : now) {
        const auto found = known_.find(id);
        if (found == known_.end() || found->second.root != key.root) {
            events.push_back({DeviceEvent::Type::Arrived, key});
        }
    }
    known_ = std::move(now);
    return events;
}

std::vector<UsbKey> KeyTracker::current() const {
    std::vector<UsbKey> keys;
    for (const auto& [id, key] : known_) {
        (void)id;
        keys.push_back(key);
    }
    return keys;
}

} // namespace cdpusb
