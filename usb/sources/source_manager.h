#pragma once

// SourceManager (§3.1, §4) : clés physiques (via IDeviceWatcher) et clés virtuelles
// (dossier local ou partage réseau). Il signale insertions, retraits et changements
// de disponibilité par une file d'événements, lue une fois par image par le fil de
// rendu. Aucune entrée/sortie n'est faite par les appels que le rendu peut faire :
// les contrôles de disponibilité tournent dans leur propre fil, avec délai

#include "device_watcher.h"
#include "folder_tools.h"
#include "usb/settings/usb_settings.h"
#include "usb/store/store.h"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace cdpusb {

struct SourceEvent {
    enum class Type {
        KeyArrived,        // clé physique montée
        KeyRemoved,        // clé physique retirée, ou dossier local disparu (EF-SRC-14)
        KeyOnline,         // clé virtuelle accessible
        KeyOffline,        // partage réseau inaccessible : la clé reste insérée (EF-SRC-14)
        RemovalRequested,  // le système demande l'éjection (EF-SRC-12)
        KeyNotMounted,     // « CLÉ NON MONTÉE »
        KeysChanged        // liste modifiée : ajout, renommage, retrait d'une clé virtuelle
    };
    Type type{Type::KeysChanged};
    UsbKey key;
};

struct SourceOptions {
    int probeIntervalMs{3000};   // contrôle de disponibilité des clés virtuelles
    int probeTimeoutMs{3000};    // EF-SRC-07
};

class SourceManager {
public:
    // `store` peut être nul. `settingsFile` : usb.json, où les clés virtuelles sont
    // enregistrées
    SourceManager(std::unique_ptr<IDeviceWatcher> watcher, std::unique_ptr<IFolderProbe> probe,
                  Store* store, std::filesystem::path settingsFile, SourceOptions options = {});
    ~SourceManager();
    SourceManager(const SourceManager&) = delete;
    SourceManager& operator=(const SourceManager&) = delete;

    // Charge les réglages, énumère les clés physiques présentes (sans événement),
    // lance la surveillance et le contrôle de disponibilité. Les clés virtuelles sont
    // d'abord hors ligne : le premier contrôle les signale (KeyOnline), pour ne
    // jamais retarder le démarrage (ENF-09)
    void start();
    // Arrête les fils sans attendre une entrée/sortie bloquée
    void stop();

    std::vector<UsbKey> keys() const;
    std::optional<UsbKey> find(const std::string& id) const;
    // Clé à insérer au démarrage : la dernière utilisée si elle est là (EF-SRC-03)
    std::optional<UsbKey> startupKey(const std::string& lastKeyId) const;

    enum class AddResult { Added, Duplicate, TooMany, NotFound };
    // Crée une clé virtuelle. Bloque jusqu'à 3 s : jamais depuis le fil de rendu
    AddResult addFolder(const std::filesystem::path& folder, const std::string& name = {},
                        UsbKey* added = nullptr);
    bool renameKey(const std::string& id, const std::string& name);
    // Retire une clé virtuelle de la liste ; ses fichiers sont intacts, son index et
    // sa reprise sont supprimés (EF-SRC-15)
    bool removeKey(const std::string& id);

    std::vector<SourceEvent> takeEvents();
    // Appelé (par n'importe quel fil) quand un événement est ajouté : réveille le rendu
    void setWakeCallback(std::function<void()> wake);
    // Appelé de façon synchrone, par le fil de surveillance, à la demande d'éjection :
    // doit arrêter la lecture et fermer les fichiers de la clé, en moins de quelques
    // secondes (EF-SRC-12)
    void setPrepareRemoval(std::function<void(const UsbKey&)> prepare);

    // Contrôle immédiat des clés virtuelles (tests) ; rend quand il est fait
    void checkNow();
    // Idem sans attendre la réponse (fil de rendu)
    void requestCheck();

    // Adresse de contact de MusicBrainz, enregistrée dans usb.json avec les clés virtuelles
    void setContact(const std::string& contact);

    static constexpr const char* kTooManyMessage = "8 CLÉS AU MAXIMUM";

private:
    void onDeviceEvent(const DeviceEvent& event);
    void probeLoop();
    void probeAll();
    void push(SourceEvent event);
    void saveLocked();

    std::unique_ptr<IDeviceWatcher> watcher_;
    std::shared_ptr<IFolderProbe> probe_;
    Store* store_;
    std::filesystem::path settingsFile_;
    SourceOptions options_;

    mutable std::mutex mutex_;
    UsbSettings settings_;
    std::vector<UsbKey> physical_;
    std::vector<UsbKey> virtualKeys_;
    std::vector<SourceEvent> events_;
    std::function<void()> wake_;
    std::function<void(const UsbKey&)> prepare_;

    std::thread probeThread_;
    std::mutex probeMutex_;
    std::condition_variable probeWake_;
    bool probeQuit_{false};
    bool probeNow_{false};
    bool first_{true};
    uint64_t probeDone_{0};
    uint64_t probeRequested_{0};
    std::atomic<bool> started_{false};
};

} // namespace cdpusb
