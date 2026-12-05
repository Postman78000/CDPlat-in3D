// Surveillance des volumes sous Android (EF-AND-36, EF-AND-39).
// Jalon A0 : aucune clé n'est détectée ; les événements de montage de StorageManager
// seront relayés par JNI au jalon A4. L'interface est celle de Windows et de Linux

#include "usb/sources/device_watcher.h"

namespace cdpusb {

namespace {

class AndroidWatcher : public IDeviceWatcher {
public:
    std::vector<UsbKey> enumerate() override { return {}; }
    void start(std::function<void(const DeviceEvent&)>) override {}
    void stop() override {}
};

} // namespace

std::unique_ptr<IDeviceWatcher> makeDeviceWatcher() {
    return std::make_unique<AndroidWatcher>();
}

} // namespace cdpusb
