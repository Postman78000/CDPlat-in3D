// Surveillance des clés USB sous Linux (EF-SRC-02) : libudev (sous-système « block »,
// ID_BUS=usb) pour savoir quelles partitions sont des clés, et /proc/self/mountinfo
// pour savoir où elles sont montées. L'application ne monte jamais rien : une clé
// sans montage après 2 s donne « CLÉ NON MONTÉE », et un montage tardif l'insère

#include "usb/sources/device_watcher.h"
#include "usb/sources/key_tracker.h"
#include "usb/sources/mountinfo.h"

#include <libudev.h>
#include <poll.h>
#include <unistd.h>

#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

namespace cdpusb {

namespace {

constexpr int kMountWaitMs = 2000;        // EF-SRC-02
constexpr int kPollMs = 500;

std::string property(udev_device* device, const char* name) {
    const char* value = udev_device_get_property_value(device, name);
    return value ? value : "";
}

std::string readFile(const char* path) {
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

struct Snapshot {
    std::vector<UsbKey> mounted;
    std::vector<UsbKey> unmounted;     // clés branchées mais sans montage
};

Snapshot takeSnapshot(udev* context) {
    Snapshot snap;
    if (!context) {
        return snap;
    }
    const std::vector<MountEntry> mounts = parseMountInfo(readFile("/proc/self/mountinfo"));
    udev_enumerate* list = udev_enumerate_new(context);
    udev_enumerate_add_match_subsystem(list, "block");
    udev_enumerate_add_match_property(list, "ID_BUS", "usb");
    udev_enumerate_scan_devices(list);
    for (udev_list_entry* entry = udev_enumerate_get_list_entry(list); entry;
         entry = udev_list_entry_get_next(entry)) {
        udev_device* device = udev_device_new_from_syspath(context, udev_list_entry_get_name(entry));
        if (!device) {
            continue;
        }
        const char* node = udev_device_get_devnode(device);
        // Seules les partitions (ou disques) qui portent un système de fichiers
        if (node && property(device, "ID_FS_USAGE") == "filesystem") {
            UsbKey key;
            key.id = property(device, "ID_FS_UUID");
            if (key.id.empty()) {
                key.id = property(device, "ID_SERIAL_SHORT") + "-" + property(device, "ID_PART_ENTRY_NUMBER");
            }
            key.label = property(device, "ID_FS_LABEL");
            if (key.label.empty()) {
                key.label = key.id;
            }
            key.kind = UsbKey::Kind::Physical;
            key.online = true;
            bool found = false;
            for (const MountEntry& mount : mounts) {
                if (mount.source == node && mount.root == "/") {
                    key.root = mount.mountPoint;
                    found = true;
                    break;
                }
            }
            (found ? snap.mounted : snap.unmounted).push_back(std::move(key));
        }
        udev_device_unref(device);
    }
    udev_enumerate_unref(list);
    return snap;
}

class LinuxWatcher : public IDeviceWatcher {
public:
    LinuxWatcher() { context_ = udev_new(); }
    ~LinuxWatcher() override {
        stop();
        if (context_) {
            udev_unref(context_);
        }
    }

    std::vector<UsbKey> enumerate() override { return takeSnapshot(context_).mounted; }

    void start(std::function<void(const DeviceEvent&)> callback) override {
        if (thread_.joinable() || !context_) {
            return;
        }
        callback_ = std::move(callback);
        if (pipe(stop_) != 0) {
            return;
        }
        thread_ = std::thread([this] { run(); });
    }

    void stop() override {
        if (!thread_.joinable()) {
            return;
        }
        const char byte = 1;
        if (write(stop_[1], &byte, 1) < 0) {
            // le fil s'arrêtera au prochain réveil
        }
        thread_.join();
        close(stop_[0]);
        close(stop_[1]);
    }

private:
    void run() {
        udev_monitor* monitor = udev_monitor_new_from_netlink(context_, "udev");
        if (monitor) {
            udev_monitor_filter_add_match_subsystem_devtype(monitor, "block", nullptr);
            udev_monitor_enable_receiving(monitor);
        }
        const int mountFd = open("/proc/self/mountinfo", O_RDONLY | O_CLOEXEC);
        std::map<std::string, std::chrono::steady_clock::time_point> waiting;
        std::map<std::string, bool> reported;
        tracker_.update(takeSnapshot(context_).mounted);        // état de départ
        for (;;) {
            pollfd fds[3] = {{stop_[0], POLLIN, 0},
                             {monitor ? udev_monitor_get_fd(monitor) : -1, POLLIN, 0},
                             {mountFd, POLLPRI, 0}};
            const int ready = poll(fds, 3, kPollMs);
            if (ready > 0 && (fds[0].revents & POLLIN)) {
                break;
            }
            if (monitor && ready > 0 && (fds[1].revents & POLLIN)) {
                while (udev_device* device = udev_monitor_receive_device(monitor)) {
                    udev_device_unref(device);
                }
            }
            // État complet à chaque réveil, y compris sur le délai : les montages tardifs
            // sont vus même sans notification
            const Snapshot snap = takeSnapshot(context_);
            for (const DeviceEvent& event : tracker_.update(snap.mounted)) {
                if (callback_) {
                    callback_(event);
                }
            }
            const auto now = std::chrono::steady_clock::now();
            std::map<std::string, std::chrono::steady_clock::time_point> still;
            for (const UsbKey& key : snap.unmounted) {
                const auto before = waiting.find(key.id);
                const auto since = before == waiting.end() ? now : before->second;
                still[key.id] = since;
                if (now - since >= std::chrono::milliseconds(kMountWaitMs) && !reported[key.id]) {
                    reported[key.id] = true;
                    if (callback_) {
                        callback_({DeviceEvent::Type::NotMounted, key});
                    }
                }
            }
            for (auto it = reported.begin(); it != reported.end();) {
                it = still.count(it->first) ? std::next(it) : reported.erase(it);
            }
            waiting = std::move(still);
        }
        if (mountFd >= 0) {
            close(mountFd);
        }
        if (monitor) {
            udev_monitor_unref(monitor);
        }
    }

    udev* context_{nullptr};
    std::function<void(const DeviceEvent&)> callback_;
    std::thread thread_;
    int stop_[2]{-1, -1};
    KeyTracker tracker_;
};

} // namespace

std::unique_ptr<IDeviceWatcher> makeDeviceWatcher() {
    return std::make_unique<LinuxWatcher>();
}

} // namespace cdpusb
