#pragma once

// Passe d'un état (« les clés présentes ») à des événements : arrivées et retraits.
// Commun aux surveillances Windows et Linux, qui relisent tout l'état à chaque
// notification du système plutôt que d'interpréter chacune

#include "device_watcher.h"
#include "usb_key.h"

#include <map>
#include <string>
#include <vector>

namespace cdpusb {

class KeyTracker {
public:
    // `present` : clés présentes maintenant. Rend, dans l'ordre : les retraits, puis
    // les arrivées. Une clé dont le point de montage change est retirée puis arrivée
    std::vector<DeviceEvent> update(const std::vector<UsbKey>& present);
    std::vector<UsbKey> current() const;

private:
    std::map<std::string, UsbKey> known_;
};

} // namespace cdpusb
