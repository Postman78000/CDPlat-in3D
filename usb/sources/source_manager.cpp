#include "source_manager.h"

#include "core/platform_paths.h"
#include "usb/library/text.h"

#include <algorithm>
#include <chrono>

namespace cdpusb {

namespace fs = std::filesystem;

SourceManager::SourceManager(std::unique_ptr<IDeviceWatcher> watcher,
                             std::unique_ptr<IFolderProbe> probe, Store* store,
                             fs::path settingsFile, SourceOptions options)
    : watcher_(std::move(watcher)),
      probe_(std::move(probe)),
      store_(store),
      settingsFile_(std::move(settingsFile)),
      options_(options) {}

SourceManager::~SourceManager() {
    stop();
}

void SourceManager::start() {
    if (started_.exchange(true)) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        settings_ = loadSettings(settingsFile_).settings;
        virtualKeys_.clear();
        for (const VirtualKeyEntry& entry : settings_.virtualKeys) {
            UsbKey key;
            key.root = cdp::pathFromUtf8(entry.path);
            key.id = keyIdForFolder(key.root);
            key.label = entry.name.empty() ? defaultFolderLabel(key.root) : entry.name;
            // Le type exact est déterminé après le premier contrôle réussi : le
            // demander à un partage perdu pourrait bloquer
            key.kind = looksLikeNetworkPath(entry.path) ? UsbKey::Kind::Network
                                                       : UsbKey::Kind::LocalFolder;
            key.online = false;
            virtualKeys_.push_back(std::move(key));
        }
        physical_ = watcher_ ? watcher_->enumerate() : std::vector<UsbKey>();
    }
    if (watcher_) {
        watcher_->start([this](const DeviceEvent& event) { onDeviceEvent(event); });
    }
    probeThread_ = std::thread([this] { probeLoop(); });
}

void SourceManager::stop() {
    if (!started_.exchange(false)) {
        return;
    }
    if (watcher_) {
        watcher_->stop();
    }
    {
        std::lock_guard<std::mutex> lock(probeMutex_);
        probeQuit_ = true;
    }
    probeWake_.notify_all();
    if (probeThread_.joinable()) {
        probeThread_.join();
    }
}

std::vector<UsbKey> SourceManager::keys() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<UsbKey> all = physical_;
    all.insert(all.end(), virtualKeys_.begin(), virtualKeys_.end());
    return all;
}

std::optional<UsbKey> SourceManager::find(const std::string& id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto* list : {&physical_, &virtualKeys_}) {
        for (const UsbKey& key : *list) {
            if (key.id == id) {
                return key;
            }
        }
    }
    return std::nullopt;
}

std::optional<UsbKey> SourceManager::startupKey(const std::string& lastKeyId) const {
    if (lastKeyId.empty()) {
        return std::nullopt;
    }
    const std::optional<UsbKey> key = find(lastKeyId);
    return (key && key->online) ? key : std::nullopt;
}

void SourceManager::setWakeCallback(std::function<void()> wake) {
    std::lock_guard<std::mutex> lock(mutex_);
    wake_ = std::move(wake);
}

void SourceManager::setPrepareRemoval(std::function<void(const UsbKey&)> prepare) {
    std::lock_guard<std::mutex> lock(mutex_);
    prepare_ = std::move(prepare);
}

std::vector<SourceEvent> SourceManager::takeEvents() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<SourceEvent> out;
    out.swap(events_);
    return out;
}

void SourceManager::push(SourceEvent event) {
    std::function<void()> wake;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        events_.push_back(std::move(event));
        wake = wake_;
    }
    if (wake) {
        wake();
    }
}

void SourceManager::onDeviceEvent(const DeviceEvent& event) {
    switch (event.type) {
    case DeviceEvent::Type::Arrived: {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            physical_.erase(std::remove_if(physical_.begin(), physical_.end(),
                                           [&](const UsbKey& k) { return k.id == event.key.id; }),
                            physical_.end());
            physical_.push_back(event.key);
        }
        push({SourceEvent::Type::KeyArrived, event.key});
        break;
    }
    case DeviceEvent::Type::Removed: {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            physical_.erase(std::remove_if(physical_.begin(), physical_.end(),
                                           [&](const UsbKey& k) { return k.id == event.key.id; }),
                            physical_.end());
        }
        push({SourceEvent::Type::KeyRemoved, event.key});
        break;
    }
    case DeviceEvent::Type::RemovalRequested: {
        std::function<void(const UsbKey&)> prepare;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            prepare = prepare_;
        }
        push({SourceEvent::Type::RemovalRequested, event.key});
        if (prepare) {
            prepare(event.key);       // synchrone : le système attend
        }
        break;
    }
    case DeviceEvent::Type::NotMounted:
        push({SourceEvent::Type::KeyNotMounted, event.key});
        break;
    }
}

// ---------------------------------------------------------------- clés virtuelles

SourceManager::AddResult SourceManager::addFolder(const fs::path& folder, const std::string& name,
                                                  UsbKey* added) {
    std::error_code ec;
    const fs::path canonical = fs::weakly_canonical(folder, ec);
    const fs::path root = ec ? folder : canonical;
    const std::string id = keyIdForFolder(root);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const UsbKey& key : virtualKeys_) {
            if (key.id == id) {
                return AddResult::Duplicate;
            }
        }
        if (virtualKeys_.size() >= kMaxVirtualKeys) {
            return AddResult::TooMany;
        }
    }
    if (!probe_->probe(root, options_.probeTimeoutMs)) {
        return AddResult::NotFound;
    }
    UsbKey key;
    key.id = id;
    key.root = root;
    key.label = name.empty() ? defaultFolderLabel(root) : limitText(name);
    key.kind = classifyFolder(root);
    key.online = true;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (virtualKeys_.size() >= kMaxVirtualKeys) {
            return AddResult::TooMany;
        }
        virtualKeys_.push_back(key);
        saveLocked();
    }
    if (added) {
        *added = key;
    }
    push({SourceEvent::Type::KeysChanged, key});
    return AddResult::Added;
}

bool SourceManager::renameKey(const std::string& id, const std::string& name) {
    UsbKey changed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = std::find_if(virtualKeys_.begin(), virtualKeys_.end(),
                                        [&](const UsbKey& k) { return k.id == id; });
        if (found == virtualKeys_.end()) {
            return false;
        }
        const std::string label = limitText(trim(name));
        found->label = label.empty() ? defaultFolderLabel(found->root) : label;
        changed = *found;
        saveLocked();
    }
    push({SourceEvent::Type::KeysChanged, changed});
    return true;
}

bool SourceManager::removeKey(const std::string& id) {
    UsbKey removed;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto found = std::find_if(virtualKeys_.begin(), virtualKeys_.end(),
                                        [&](const UsbKey& k) { return k.id == id; });
        if (found == virtualKeys_.end()) {
            return false;
        }
        removed = *found;
        virtualKeys_.erase(found);
        saveLocked();
    }
    if (store_) {
        store_->removeKey(id);               // index et reprise, pas les fichiers (EF-SRC-15)
    }
    push({SourceEvent::Type::KeysChanged, removed});
    return true;
}

void SourceManager::setContact(const std::string& contact) {
    std::lock_guard<std::mutex> lock(mutex_);
    settings_.contact = contact;
    saveLocked();
}

void SourceManager::saveLocked() {
    settings_.virtualKeys.clear();
    for (const UsbKey& key : virtualKeys_) {
        const bool custom = key.label != defaultFolderLabel(key.root);
        settings_.virtualKeys.push_back({cdp::pathToUtf8(key.root), custom ? key.label : std::string()});
    }
    saveSettings(settingsFile_, settings_);
}

// ---------------------------------------------------------------- disponibilité

void SourceManager::checkNow() {
    std::unique_lock<std::mutex> lock(probeMutex_);
    const uint64_t wanted = ++probeRequested_;
    probeNow_ = true;
    probeWake_.notify_all();
    probeWake_.wait_for(lock, std::chrono::seconds(30),
                        [&] { return probeDone_ >= wanted || probeQuit_; });
}

void SourceManager::requestCheck() {
    std::lock_guard<std::mutex> lock(probeMutex_);
    ++probeRequested_;
    probeNow_ = true;
    probeWake_.notify_all();
}

void SourceManager::probeLoop() {
    for (;;) {
        uint64_t serving = 0;
        {
            std::unique_lock<std::mutex> lock(probeMutex_);
            if (!probeNow_ && !probeQuit_) {
                probeWake_.wait_for(lock, std::chrono::milliseconds(first_ ? 0 : options_.probeIntervalMs),
                                    [&] { return probeNow_ || probeQuit_; });
            }
            first_ = false;
            if (probeQuit_) {
                return;
            }
            probeNow_ = false;
            serving = probeRequested_;
        }
        probeAll();
        {
            std::lock_guard<std::mutex> lock(probeMutex_);
            probeDone_ = std::max(probeDone_, serving);
        }
        probeWake_.notify_all();
    }
}

void SourceManager::probeAll() {
    struct Job {
        std::string id;
        fs::path root;
        bool ok{false};
    };
    std::vector<Job> jobs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const UsbKey& key : virtualKeys_) {
            jobs.push_back({key.id, key.root, false});
        }
    }
    if (jobs.empty()) {
        return;
    }
    // Un fil par clé : un partage perdu ne retarde pas les autres. Les fils sont
    // abandonnés à la fermeture plutôt qu'attendus
    struct Shared {
        std::mutex mutex;
        std::condition_variable done;
        std::vector<Job> jobs;
        std::vector<char> finished;
    };
    auto shared = std::make_shared<Shared>();
    shared->jobs = jobs;
    shared->finished.assign(jobs.size(), 0);
    for (size_t i = 0; i < jobs.size(); ++i) {
        std::thread([shared, i, probe = probe_, timeout = options_.probeTimeoutMs] {
            const bool ok = probe->probe(shared->jobs[i].root, timeout);
            std::lock_guard<std::mutex> lock(shared->mutex);
            shared->jobs[i].ok = ok;
            shared->finished[i] = 1;
            shared->done.notify_all();
        }).detach();
    }
    {
        std::unique_lock<std::mutex> lock(shared->mutex);
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::milliseconds(options_.probeTimeoutMs + 2000);
        while (std::any_of(shared->finished.begin(), shared->finished.end(),
                           [](char f) { return f == 0; })) {
            if (std::chrono::steady_clock::now() >= deadline) {
                break;
            }
            shared->done.wait_for(lock, std::chrono::milliseconds(50));
            {
                std::lock_guard<std::mutex> quitLock(probeMutex_);
                if (probeQuit_) {
                    return;
                }
            }
        }
        jobs = shared->jobs;
        for (size_t i = 0; i < jobs.size(); ++i) {
            if (!shared->finished[i]) {
                jobs[i].ok = false;      // pas revenu à temps : hors ligne
            }
        }
    }
    std::vector<SourceEvent> events;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const Job& job : jobs) {
            const auto found = std::find_if(virtualKeys_.begin(), virtualKeys_.end(),
                                            [&](const UsbKey& k) { return k.id == job.id; });
            if (found == virtualKeys_.end() || found->online == job.ok) {
                continue;
            }
            found->online = job.ok;
            if (job.ok) {
                found->kind = classifyFolder(found->root);    // accessible : sans risque
                events.push_back({SourceEvent::Type::KeyOnline, *found});
            } else if (found->kind == UsbKey::Kind::LocalFolder) {
                events.push_back({SourceEvent::Type::KeyRemoved, *found});   // EF-SRC-14
            } else {
                events.push_back({SourceEvent::Type::KeyOffline, *found});
            }
        }
    }
    for (SourceEvent& event : events) {
        push(std::move(event));
    }
}

} // namespace cdpusb
