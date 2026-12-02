#pragma once

// IDeviceWatcher : détection des clés USB physiques (EF-SRC-01, 02, 12). Une
// implémentation par système (usb/platform/) ; les tests utilisent une doublure

#include "usb_key.h"

#include <functional>
#include <memory>
#include <vector>

namespace cdpusb {

struct DeviceEvent {
    enum class Type {
        Arrived,         // volume monté et utilisable
        Removed,         // volume disparu
        RemovalRequested,// le système demande l'éjection : fermer tous les fichiers (EF-SRC-12)
        NotMounted       // clé branchée mais aucun montage après 2 s (EF-SRC-02) : « CLÉ NON MONTÉE »
    };
    Type type{Type::Arrived};
    UsbKey key;
};

class IDeviceWatcher {
public:
    virtual ~IDeviceWatcher() = default;

    // Clés physiques présentes en ce moment (appelable avant ou sans start())
    virtual std::vector<UsbKey> enumerate() = 0;
    // Démarre la surveillance. `callback` est appelé par un fil du watcher, jamais
    // avec un verrou du watcher. Pour RemovalRequested, l'appel est synchrone : le
    // système attend son retour (au plus quelques secondes) avant d'ouvrir l'éjection
    virtual void start(std::function<void(const DeviceEvent&)> callback) = 0;
    // Arrête la surveillance et attend la fin du fil, sans attendre d'entrée/sortie
    virtual void stop() = 0;
};

// Surveillance du système courant (usb/platform/win32 ou linux)
std::unique_ptr<IDeviceWatcher> makeDeviceWatcher();

} // namespace cdpusb
