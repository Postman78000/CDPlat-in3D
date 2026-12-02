#pragma once

// Doublures des sources du lecteur USB pour les tests : surveillance et contrôle de
// disponibilité pilotés par le test

#include "usb/sources/device_watcher.h"
#include "usb/sources/folder_tools.h"
#include "usb/sources/source_manager.h"
#include "core/platform_paths.h"

#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace usbtest {

using namespace cdpusb;

inline SourceOptions fastSourceOptions() {
    SourceOptions o;
    o.probeIntervalMs = 40;
    o.probeTimeoutMs = 150;
    return o;
}

inline UsbKey physicalKey(const std::string& id, const std::string& label, const std::string& root) {
    UsbKey key;
    key.id = id;
    key.label = label;
    key.root = root;
    key.kind = UsbKey::Kind::Physical;
    return key;
}

class FakeWatcher : public IDeviceWatcher {
public:
    std::vector<UsbKey> enumerate() override { return present; }
    void start(std::function<void(const DeviceEvent&)> cb) override {
        callback = std::move(cb);
        started = true;
    }
    void stop() override { stopped = true; }
    void emit(DeviceEvent::Type type, const UsbKey& key) { callback({type, key}); }

    std::vector<UsbKey> present;
    std::function<void(const DeviceEvent&)> callback;
    bool started{false};
    bool stopped{false};
};

class FakeProbe : public IFolderProbe {
public:
    bool probe(const std::filesystem::path& folder, int timeoutMs) override {
        const std::string key = cdp::pathToUtf8(folder);
        std::unique_lock<std::mutex> lock(mutex);
        ++calls[key];
        if (hung.count(key)) {
            changed.wait_for(lock, std::chrono::milliseconds(timeoutMs), [&] { return !hung.count(key); });
            return false;                       // comme la vraie vérification : délai dépassé
        }
        const auto found = online.find(key);
        return found != online.end() && found->second;
    }
    void set(const std::string& key, bool value) {
        std::lock_guard<std::mutex> lock(mutex);
        online[key] = value;
    }
    void hang(const std::string& key, bool value) {
        std::lock_guard<std::mutex> lock(mutex);
        if (value) {
            hung.insert(key);
        } else {
            hung.erase(key);
        }
        changed.notify_all();
    }
    int callsFor(const std::string& key) {
        std::lock_guard<std::mutex> lock(mutex);
        return calls[key];
    }

    std::mutex mutex;
    std::condition_variable changed;
    std::map<std::string, bool> online;
    std::set<std::string> hung;
    std::map<std::string, int> calls;
};


} // namespace usbtest
