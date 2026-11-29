#include "BluetoothHidHostListener.hpp"
#include "../core/platform.h"
#include "runtime_log.h"

#if CDP_OS_LINUX
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <vector>

#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
struct InputSource {
    std::string path;
    std::string name;
    int fd{-1};
};

std::vector<InputSource> openInputEventSources(const std::string& preferredDeviceName) {
    std::vector<InputSource> result;

    DIR* dir = opendir("/dev/input");
    if (!dir) {
        return result;
    }

    dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        const std::string name = entry->d_name;
        if (name.rfind("event", 0) != 0) {
            continue;
        }

        InputSource source;
        source.path = std::string("/dev/input/") + name;
        source.fd = open(source.path.c_str(), O_RDONLY | O_NONBLOCK);
        if (source.fd < 0) {
            continue;
        }

        unsigned long evbit = 0;
        if (ioctl(source.fd, EVIOCGBIT(0, sizeof(evbit)), &evbit) < 0) {
            close(source.fd);
            continue;
        }

        if ((evbit & (1UL << EV_KEY)) == 0) {
            close(source.fd);
            continue;
        }

        char devName[256] = {0};
        if (ioctl(source.fd, EVIOCGNAME(sizeof(devName)), devName) >= 0) {
            source.name = devName;
        }

        result.push_back(std::move(source));
    }

    closedir(dir);

    if (!preferredDeviceName.empty()) {
        std::stable_sort(result.begin(), result.end(), [&preferredDeviceName](const InputSource& a, const InputSource& b) {
            const bool aMatch = a.name.find(preferredDeviceName) != std::string::npos;
            const bool bMatch = b.name.find(preferredDeviceName) != std::string::npos;
            return aMatch && !bMatch;
        });
    }

    return result;
}

void closeInputEventSources(std::vector<InputSource>& sources) {
    for (auto& source : sources) {
        if (source.fd >= 0) {
            close(source.fd);
            source.fd = -1;
        }
    }
    sources.clear();
}
}

BluetoothHidHostListener::BluetoothHidHostListener()
    : running_(false) {}

BluetoothHidHostListener::~BluetoothHidHostListener() {
    stop();
}

bool BluetoothHidHostListener::start(KeyEventCallback callback, const std::string& preferredDeviceName) {
    if (running_) {
        return true;
    }

    if (!callback) {
        return false;
    }

    callback_ = std::move(callback);
    preferredDeviceName_ = preferredDeviceName;
    running_ = true;
    listenThread_ = std::thread([this]() {
        listenLoop();
    });
    return true;
}

void BluetoothHidHostListener::stop() {
    if (!running_) {
        return;
    }

    running_ = false;
    if (listenThread_.joinable()) {
        listenThread_.join();
    }
}

bool BluetoothHidHostListener::isRunning() const {
    return running_;
}

void BluetoothHidHostListener::listenLoop() {
    std::vector<InputSource> sources;
    int refreshTick = 0;

    while (running_) {
        if (sources.empty() || (refreshTick % 5) == 0) {
            closeInputEventSources(sources);
            sources = openInputEventSources(preferredDeviceName_);
            if (!sources.empty()) {
                runtime_log::verboseEnvf(
                    "[BluetoothHID] Listening on %zu input source(s)%s\n",
                    sources.size(),
                    preferredDeviceName_.empty() ? "" : " (preferred device prioritized)");
            }
        }

        if (sources.empty()) {
            ++refreshTick;
            usleep(250000);
            continue;
        }

        std::vector<pollfd> fds;
        fds.reserve(sources.size());
        for (const auto& source : sources) {
            pollfd p{};
            p.fd = source.fd;
            p.events = POLLIN;
            p.revents = 0;
            fds.push_back(p);
        }

        const int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), 500);
        if (!running_) {
            break;
        }

        if (ready <= 0) {
            ++refreshTick;
            continue;
        }

        for (size_t i = 0; i < fds.size(); ++i) {
            if ((fds[i].revents & POLLIN) == 0) {
                continue;
            }

            input_event event{};
            while (read(fds[i].fd, &event, sizeof(event)) == static_cast<ssize_t>(sizeof(event))) {
                if (event.type != EV_KEY || !callback_) {
                    continue;
                }
                callback_(event.code, event.value, sources[i].name);
            }

            if ((fds[i].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
                runtime_log::warningf("[BluetoothHID] Input source closed: %s (%s)",
                                      sources[i].path.c_str(),
                                      sources[i].name.c_str());
                closeInputEventSources(sources);
                break;
            }
        }

        ++refreshTick;
    }

    closeInputEventSources(sources);
}

#else // les touches multimédia arrivent par l'interface sous Windows

BluetoothHidHostListener::BluetoothHidHostListener() : running_(false) {}
BluetoothHidHostListener::~BluetoothHidHostListener() = default;
bool BluetoothHidHostListener::start(KeyEventCallback, const std::string&) { return false; }
void BluetoothHidHostListener::stop() {}
bool BluetoothHidHostListener::isRunning() const { return false; }
void BluetoothHidHostListener::listenLoop() {}

#endif // CDP_OS_LINUX
