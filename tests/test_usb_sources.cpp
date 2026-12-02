// Sources : SourceManager avec doublures (insertion, retrait, éjection demandée, clés
// virtuelles, disponibilité, lecture bloquée), réglages usb.json, analyse de mountinfo,
// type et identifiant des dossiers. Exigences couvertes : EF-SRC-01 à 07, 12 à 15, ENF-09

#include "core/platform.h"
#include "core/platform_paths.h"
#include "test_check.h"
#include "usb_io_support.h"
#include "usb/library/text.h"
#include "usb/sources/folder_picker.h"
#include "usb/sources/key_tracker.h"
#include "usb/sources/mountinfo.h"
#include "usb/sources/source_manager.h"
#include "usb_library_support.h"

#include <condition_variable>
#include <cstdio>
#include <map>
#include <set>
#include <thread>

using namespace cdpusb;
using namespace usbtest;
using Type = SourceEvent::Type;

namespace {

UsbKey physicalKey(const std::string& id, const std::string& label, const std::string& root) {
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

// Le gestionnaire possède les doublures ; le test garde des pointeurs
struct Harness {
    FakeWatcher* watcher{nullptr};
    FakeProbe* probe{nullptr};
    std::unique_ptr<SourceManager> manager;

    Harness(const std::filesystem::path& settings, Store* store = nullptr, SourceOptions options = fast()) {
        auto w = std::make_unique<FakeWatcher>();
        auto p = std::make_unique<FakeProbe>();
        watcher = w.get();
        probe = p.get();
        manager = std::make_unique<SourceManager>(std::move(w), std::move(p), store, settings, options);
    }
    static SourceOptions fast() {
        SourceOptions o;
        o.probeIntervalMs = 40;
        o.probeTimeoutMs = 150;
        return o;
    }
    int count(const std::vector<SourceEvent>& events, Type type) const {
        return static_cast<int>(std::count_if(events.begin(), events.end(),
                                              [type](const SourceEvent& e) { return e.type == type; }));
    }
    // Attend un événement du type voulu, en cumulant ceux reçus
    bool waitEvent(Type type, std::vector<SourceEvent>& got, int timeoutMs = 3000) {
        return waitUntil(
            [&] {
                for (SourceEvent& e : manager->takeEvents()) {
                    got.push_back(std::move(e));
                }
                return count(got, type) > 0;
            },
            timeoutMs);
    }
};

void writeSettings(const std::filesystem::path& file, const std::vector<std::string>& paths) {
    UsbSettings settings;
    for (const std::string& path : paths) {
        settings.virtualKeys.push_back({path, ""});
    }
    CHECK(saveSettings(file, settings));
}

void testPhysicalKeys() {
    TempDir dir("sources");
    Harness h(dir / "usb.json");
    h.watcher->present = {physicalKey("AAAA", "MA CLE", "E:\\")};
    std::atomic<int> wakes{0};
    h.manager->setWakeCallback([&] { ++wakes; });
    h.manager->start();
    CHECK(h.watcher->started);
    // Les clés déjà présentes sont connues sans événement (EF-SRC-03)
    CHECK(h.manager->keys().size() == 1);
    CHECK(h.manager->takeEvents().empty());
    CHECK(h.manager->startupKey("AAAA").has_value());
    CHECK(!h.manager->startupKey("ZZZZ").has_value());
    CHECK(!h.manager->startupKey("").has_value());

    // Arrivée
    const UsbKey second = physicalKey("BBBB", "AUTRE", "F:\\");
    h.watcher->emit(DeviceEvent::Type::Arrived, second);
    auto events = h.manager->takeEvents();
    CHECK(events.size() == 1 && events[0].type == Type::KeyArrived && events[0].key.id == "BBBB");
    CHECK(h.manager->keys().size() == 2);
    CHECK(h.manager->find("BBBB").has_value());
    CHECK(wakes >= 1);
    // Retrait
    h.watcher->emit(DeviceEvent::Type::Removed, second);
    events = h.manager->takeEvents();
    CHECK(events.size() == 1 && events[0].type == Type::KeyRemoved);
    CHECK(h.manager->keys().size() == 1);
    CHECK(!h.manager->find("BBBB").has_value());
    // Même clé qui revient, avec un autre point de montage
    h.watcher->emit(DeviceEvent::Type::Arrived, physicalKey("BBBB", "AUTRE", "G:\\"));
    CHECK(h.manager->find("BBBB")->root == std::filesystem::path("G:\\"));
    h.manager->takeEvents();
    // Clé sans montage (EF-SRC-02)
    h.watcher->emit(DeviceEvent::Type::NotMounted, physicalKey("CCCC", "SANS MONTAGE", ""));
    events = h.manager->takeEvents();
    CHECK(events.size() == 1 && events[0].type == Type::KeyNotMounted);
    CHECK(!h.manager->find("CCCC").has_value());
    h.manager->stop();
    CHECK(h.watcher->stopped);
}

void testRemovalRequest() {
    TempDir dir("removal");
    Harness h(dir / "usb.json");
    h.watcher->present = {physicalKey("AAAA", "CLE", "E:\\")};
    h.manager->start();
    std::string closed;
    bool eventSeenBeforeReturn = false;
    h.manager->setPrepareRemoval([&](const UsbKey& key) {
        closed = key.id;                                  // la lecture s'arrête, les fichiers se ferment
        eventSeenBeforeReturn = true;
    });
    h.watcher->emit(DeviceEvent::Type::RemovalRequested, physicalKey("AAAA", "CLE", "E:\\"));
    // Le rappel a été exécuté de façon synchrone avant le retour au système (EF-SRC-12)
    CHECK(eventSeenBeforeReturn && closed == "AAAA");
    const auto events = h.manager->takeEvents();
    CHECK(events.size() == 1 && events[0].type == Type::RemovalRequested);
}

void testVirtualKeys() {
    TempDir dir("virtual");
    TempDir music("music");
    std::filesystem::create_directories(music / "Jazz");
    const std::filesystem::path settings = dir / "usb.json";
    std::string error;
    auto store = Store::open(dir / "usb.db", error);
    CHECK(store != nullptr);
    {
        auto w = std::make_unique<FakeWatcher>();
        SourceManager manager(std::move(w), makeFolderProbe(), store.get(), settings, Harness::fast());
        manager.start();
        UsbKey added;
        CHECK(manager.addFolder(music / "Jazz", "", &added) == SourceManager::AddResult::Added);
        CHECK(added.label == "Jazz");
        CHECK(added.kind == UsbKey::Kind::LocalFolder && added.online);
        CHECK(added.id.size() == 17 && added.id[0] == 'v');
        // Même dossier, écrit autrement
        CHECK(manager.addFolder(music / "Jazz" / ".." / "Jazz") == SourceManager::AddResult::Duplicate);
        CHECK(manager.addFolder(music / "n'existe pas") == SourceManager::AddResult::NotFound);
        auto events = manager.takeEvents();
        CHECK(events.size() == 1 && events[0].type == Type::KeysChanged);
        // Renommer
        CHECK(manager.renameKey(added.id, "  Mon jazz "));
        CHECK(manager.find(added.id)->label == "Mon jazz");
        CHECK(!manager.renameKey("inconnue", "x"));
        CHECK(manager.renameKey(added.id, ""));               // retour au nom du dossier
        CHECK(manager.find(added.id)->label == "Jazz");
        CHECK(manager.renameKey(added.id, "Jazz club"));
        // Enregistré dans usb.json
        const auto loaded = loadSettings(settings);
        CHECK(loaded.found && loaded.settings.virtualKeys.size() == 1);
        CHECK(loaded.settings.virtualKeys[0].name == "Jazz club");
    }
    // Au lancement suivant : la clé est là, d'abord hors ligne (ENF-09), puis signalée
    {
        auto w = std::make_unique<FakeWatcher>();
        SourceManager manager(std::move(w), makeFolderProbe(), store.get(), settings, Harness::fast());
        manager.start();
        const auto keys = manager.keys();
        CHECK(keys.size() == 1 && keys[0].label == "Jazz club");
        std::vector<SourceEvent> got;
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (std::chrono::steady_clock::now() < end &&
               std::none_of(got.begin(), got.end(), [](const SourceEvent& e) { return e.type == Type::KeyOnline; })) {
            for (SourceEvent& e : manager.takeEvents()) {
                got.push_back(std::move(e));
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        CHECK(std::any_of(got.begin(), got.end(), [](const SourceEvent& e) { return e.type == Type::KeyOnline; }));
        CHECK(manager.keys()[0].online);
        CHECK(manager.startupKey(keys[0].id).has_value());
        // Retirer une clé : sa reprise et son index disparaissent (EF-SRC-15), pas ses fichiers
        CHECK(store->upsertTracks(keys[0].id, {sampleTrack("a.mp3", 1)}));
        ResumeState resume;
        resume.trackPath = "a.mp3";
        CHECK(store->saveResume(keys[0].id, resume));
        CHECK(manager.removeKey(keys[0].id));
        CHECK(manager.keys().empty());
        CHECK(!manager.removeKey(keys[0].id));
        CHECK(store->loadKey(keys[0].id).empty());
        CHECK(!store->loadResume(keys[0].id).has_value());
        CHECK(std::filesystem::exists(music / "Jazz"));
        CHECK(loadSettings(settings).settings.virtualKeys.empty());
    }
}

void testEightKeyLimit() {
    TempDir dir("limit");
    TempDir root("limit-root");
    SourceManager manager(std::make_unique<FakeWatcher>(), makeFolderProbe(), nullptr, dir / "usb.json",
                          Harness::fast());
    manager.start();
    for (int i = 0; i < 8; ++i) {
        const auto folder = root / ("d" + std::to_string(i));
        std::filesystem::create_directories(folder);
        CHECK(manager.addFolder(folder) == SourceManager::AddResult::Added);
    }
    std::filesystem::create_directories(root / "neuf");
    CHECK(manager.addFolder(root / "neuf") == SourceManager::AddResult::TooMany);
    CHECK(std::string(SourceManager::kTooManyMessage) == "8 CLÉS AU MAXIMUM");
    CHECK(manager.keys().size() == 8);
    // Un fichier de réglages qui en contient davantage est tronqué à 8
    std::vector<std::string> paths;
    for (int i = 0; i < 12; ++i) {
        paths.push_back((root / ("d" + std::to_string(i % 10))).string() + std::to_string(i));
    }
    writeSettings(dir / "many.json", paths);
    CHECK(loadSettings(dir / "many.json").settings.virtualKeys.size() == kMaxVirtualKeys);
}

void testAvailability() {
    TempDir dir("availability");
    const std::string local = (dir / "local").string();
    const std::string network = "\\\\serveur\\partage\\Musique";
    writeSettings(dir / "usb.json", {local, network});
    Harness h(dir / "usb.json");
    h.probe->set(local, true);
    h.probe->set(network, true);
    h.manager->start();
    // Types : le dossier local, le partage réseau (EF-SRC-06)
    const auto keys = h.manager->keys();
    CHECK(keys.size() == 2);
    CHECK(keys[0].kind == UsbKey::Kind::LocalFolder);
    CHECK(keys[1].kind == UsbKey::Kind::Network);
    std::vector<SourceEvent> got;
    CHECK(waitUntil([&] {
        for (SourceEvent& e : h.manager->takeEvents()) got.push_back(std::move(e));
        return h.count(got, Type::KeyOnline) >= 2;
    }));
    CHECK(h.manager->find(keys[0].id)->online && h.manager->find(keys[1].id)->online);

    // Partage perdu : la clé reste insérée, hors ligne (EF-SRC-14)
    h.probe->set(network, false);
    std::vector<SourceEvent> lost;
    CHECK(h.waitEvent(Type::KeyOffline, lost));
    CHECK(h.count(lost, Type::KeyRemoved) == 0);
    CHECK(h.manager->keys().size() == 2);                  // toujours dans la liste, grisée
    CHECK(!h.manager->find(keys[1].id)->online);
    CHECK(!h.manager->startupKey(keys[1].id).has_value());
    // Il revient
    h.probe->set(network, true);
    std::vector<SourceEvent> back;
    CHECK(h.waitEvent(Type::KeyOnline, back));
    CHECK(h.manager->find(keys[1].id)->online);

    // Dossier local supprimé : traité comme un retrait de clé (EF-SRC-14)
    h.probe->set(local, false);
    std::vector<SourceEvent> gone;
    CHECK(h.waitEvent(Type::KeyRemoved, gone));
    CHECK(h.count(gone, Type::KeyOffline) == 0);
    CHECK(h.manager->keys().size() == 2);                  // il reste enregistré
    h.probe->set(local, true);
    std::vector<SourceEvent> returned;
    CHECK(h.waitEvent(Type::KeyOnline, returned));
}

// Un contrôle qui ne revient pas ne bloque ni le démarrage, ni les autres clés, ni l'arrêt
void testHungProbe() {
    TempDir dir("hung");
    const std::string good = (dir / "bonne").string();
    const std::string hung = "\\\\perdu\\partage";
    writeSettings(dir / "usb.json", {hung, good});
    Harness h(dir / "usb.json");
    h.probe->set(good, true);
    h.probe->hang(hung, true);
    const auto begin = std::chrono::steady_clock::now();
    h.manager->start();
    CHECK(secondsSince(begin) < 0.5);                      // démarrage immédiat (ENF-09)
    CHECK(h.manager->keys().size() == 2);
    // La clé qui répond est signalée, pas l'autre
    std::vector<SourceEvent> got;
    CHECK(h.waitEvent(Type::KeyOnline, got));
    CHECK(got.size() == 1 && got[0].key.root == std::filesystem::path(good));
    // Le gestionnaire reste réactif pendant que le contrôle est en cours
    const auto probing = std::chrono::steady_clock::now();
    (void)h.manager->keys();
    h.manager->takeEvents();
    CHECK(secondsSince(probing) < 0.1);
    // Arrêt sans attendre le contrôle bloqué
    const auto stopping = std::chrono::steady_clock::now();
    h.manager->stop();
    CHECK(secondsSince(stopping) < 1.0);
    h.probe->hang(hung, false);
}

void testSettings() {
    TempDir dir("settings");
    const auto file = dir / "usb.json";
    // Absent : valeurs par défaut, sans avertissement
    auto loaded = loadSettings(file);
    CHECK(!loaded.found && loaded.warnings.empty());
    CHECK(loaded.settings.replayGain == "auto" && loaded.settings.preampDb == 0.0f);
    CHECK(loaded.settings.untaggedDb == -6.0f && loaded.settings.animations);

    UsbSettings s;
    s.contact = "moi@exemple.fr";
    s.replayGain = "album";
    s.preampDb = 3.5f;
    s.untaggedDb = -9.0f;
    s.localCovers = false;
    s.uiSounds = false;
    s.animations = false;
    s.virtualKeys = {{"/mnt/nas/Musique", "NAS"}, {"/home/moi/Musique", ""}};
    CHECK(saveSettings(file, s));
    CHECK(!std::filesystem::exists(dir / "usb.json.tmp"));         // écriture atomique
    loaded = loadSettings(file);
    CHECK(loaded.found && loaded.warnings.empty());
    CHECK(loaded.settings.contact == "moi@exemple.fr" && loaded.settings.replayGain == "album");
    CHECK(loaded.settings.preampDb == 3.5f && loaded.settings.untaggedDb == -9.0f);
    CHECK(!loaded.settings.localCovers && !loaded.settings.uiSounds && !loaded.settings.animations);
    CHECK(loaded.settings.virtualKeys == s.virtualKeys);

    // Valeurs invalides : défauts et avertissement, le reste est conservé
    writeFile(file,
              "{\"contact\": 5, \"replaygain\": \"fort\", \"preampli_db\": 99, \"gain_sans_tag_db\": 3,"
              " \"animations\": \"oui\", \"sons_interface\": false,"
              " \"cles_virtuelles\": [{\"chemin\": \"/a\"}, {\"nom\": \"sans chemin\"}, 7, {\"chemin\": \"/a\", \"nom\": \"doublon\"}]}");
    loaded = loadSettings(file);
    CHECK(loaded.found && loaded.warnings.size() >= 6);
    CHECK(loaded.settings.contact.empty() && loaded.settings.replayGain == "auto");
    CHECK(loaded.settings.preampDb == 0.0f && loaded.settings.untaggedDb == -6.0f);
    CHECK(loaded.settings.animations && !loaded.settings.uiSounds);
    CHECK(loaded.settings.virtualKeys.size() == 1 && loaded.settings.virtualKeys[0].path == "/a");
    // JSON illisible
    writeFile(file, "{ pas du json");
    loaded = loadSettings(file);
    CHECK(!loaded.found && loaded.warnings.size() == 1);
    writeFile(file, "[1, 2]");
    CHECK(loadSettings(file).warnings.size() == 1);
    // Écriture impossible : un dossier à la place du fichier
    std::filesystem::create_directories(dir / "bloque");
    CHECK(!saveSettings(dir / "bloque", s));
    // Emplacements : CDPLAT_IN3D_STATE_DIR remplace les dossiers de l'utilisateur
    CHECK(!usbSettingsFile().empty() && usbSettingsFile().filename() == "usb.json");
    CHECK(usbDatabaseFile().filename() == "usb.db");
}

void testMountInfo() {
    const std::string text =
        "36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw,errors=continue\n"
        "81 80 8:17 / /media/user/MA\\040CLE rw,nosuid shared:5 - vfat /dev/sdb1 rw,fmask=0022\n"
        "82 80 0:50 / /run/user/1000/gvfs rw,nosuid,nodev - fuse.gvfsd-fuse gvfsd-fuse rw\n"
        "90 80 0:61 / /mnt/nas rw,relatime shared:9 - cifs //serveur/Mon\\040partage rw,vers=3.0\n"
        "ligne sans séparateur\n"
        "91 80 8:33 /sous-dossier /mnt/bind rw - ext4 /dev/sdc1 rw\n";
    const auto mounts = parseMountInfo(text);
    CHECK(mounts.size() == 5);
    CHECK(mounts[0].id == 36 && mounts[0].parent == 35 && mounts[0].root == "/mnt1");
    CHECK(mounts[0].mountPoint == "/mnt2" && mounts[0].fsType == "ext3" && mounts[0].source == "/dev/root");
    CHECK(mounts[1].mountPoint == "/media/user/MA CLE");                // \040 décodé
    CHECK(mounts[1].fsType == "vfat" && mounts[1].source == "/dev/sdb1" && mounts[1].device == "8:17");
    CHECK(mounts[2].fsType == "fuse.gvfsd-fuse");
    CHECK(mounts[3].fsType == "cifs" && mounts[3].source == "//serveur/Mon partage");
    CHECK(mounts[4].root == "/sous-dossier");
    CHECK(parseMountInfo("").empty());
    CHECK(parseMountInfo("\n\n").empty());
}

void testKeyTracker() {
    KeyTracker tracker;
    CHECK(tracker.update({}).empty());
    auto events = tracker.update({physicalKey("A", "a", "/mnt/a"), physicalKey("B", "b", "/mnt/b")});
    CHECK(events.size() == 2 && events[0].type == DeviceEvent::Type::Arrived);
    CHECK(tracker.update({physicalKey("A", "a", "/mnt/a"), physicalKey("B", "b", "/mnt/b")}).empty());
    events = tracker.update({physicalKey("B", "b", "/mnt/b")});
    CHECK(events.size() == 1 && events[0].type == DeviceEvent::Type::Removed && events[0].key.id == "A");
    // Retrait puis arrivée dans le même relevé : les retraits d'abord
    events = tracker.update({physicalKey("B", "b", "/mnt/b2"), physicalKey("C", "c", "/mnt/c")});
    CHECK(events.size() == 3);
    CHECK(events[0].type == DeviceEvent::Type::Removed && events[1].type == DeviceEvent::Type::Arrived);
    CHECK(tracker.current().size() == 2);
    // Une clé sans identifiant est ignorée
    CHECK(tracker.update({physicalKey("", "x", "/mnt/x")}).size() == 2);   // B et C retirées
    CHECK(tracker.current().empty());
}

void testFolderTools() {
    // Type d'un dossier par son seul chemin
    CHECK(looksLikeNetworkPath("\\\\serveur\\partage\\Musique"));
    CHECK(looksLikeNetworkPath("\\\\?\\UNC\\serveur\\partage"));
    CHECK(!looksLikeNetworkPath("\\\\?\\C:\\Musique"));
    CHECK(!looksLikeNetworkPath("C:\\Musique"));
    CHECK(looksLikeNetworkPath("/run/user/1000/gvfs/smb-share:server=nas,share=musique/Jazz"));
    CHECK(looksLikeNetworkPath("/run/user/1000/gvfs"));
    CHECK(!looksLikeNetworkPath("/run/user/1000/gvfsx/Jazz"));
    CHECK(looksLikeNetworkPath("/home/moi/.gvfs/partage"));
    CHECK(!looksLikeNetworkPath("/mnt/usb/Musique"));
    CHECK(!looksLikeNetworkPath(""));

    TempDir dir("folders");
    std::filesystem::create_directories(dir / "A" / "B");
    CHECK(classifyFolder(dir / "A") == UsbKey::Kind::LocalFolder);
    // Identifiant : stable, indépendant de l'écriture du chemin
    const std::string id = keyIdForFolder(dir / "A" / "B");
    CHECK(id == keyIdForFolder(dir / "A" / "B"));
    CHECK(id == keyIdForFolder(dir / "A" / ".." / "A" / "B"));
    CHECK(id == keyIdForFolder((dir / "A" / "B").string() + std::string(1, std::filesystem::path::preferred_separator)));
    CHECK(id != keyIdForFolder(dir / "A"));
    CHECK(id.size() == 17 && id[0] == 'v');
    // Noms
    CHECK(defaultFolderLabel("/mnt/nas/Musique") == "Musique");
    CHECK(defaultFolderLabel("/mnt/nas/Musique/") == "Musique");
    CHECK(!defaultFolderLabel("/").empty());
    // Contrôle réel : existe, n'existe pas, est un fichier
    auto probe = makeFolderProbe();
    writeFile(dir / "fichier.txt", "x");
    CHECK(probe->probe(dir / "A", 1000));
    CHECK(!probe->probe(dir / "absent", 1000));
    CHECK(!probe->probe(dir / "fichier.txt", 1000));
}

// Surveillance du système : démarrage et arrêt propres, quelles que soient les clés
void testRealWatcher() {
    auto watcher = makeDeviceWatcher();
    const std::vector<UsbKey> present = watcher->enumerate();
    std::printf("clés USB présentes sur cette machine : %zu\n", present.size());
    for (const UsbKey& key : present) {
        CHECK(!key.id.empty() && !key.root.empty() && key.kind == UsbKey::Kind::Physical);
    }
    std::atomic<int> events{0};
    watcher->start([&](const DeviceEvent&) { ++events; });
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    const auto begin = std::chrono::steady_clock::now();
    watcher->stop();
    CHECK(secondsSince(begin) < 2.0);
    watcher->stop();                                      // sans effet
    // Le sélecteur de dossier existe (il n'est pas ouvert : c'est une fenêtre)
    auto picker = makeFolderPicker();
    CHECK(picker != nullptr);
    std::printf("sélecteur de dossier disponible : %s\n", picker->available() ? "oui" : "non");
}

} // namespace

int main() {
    testPhysicalKeys();
    testRemovalRequest();
    testVirtualKeys();
    testEightKeyLimit();
    testAvailability();
    testHungProbe();
    testSettings();
    testMountInfo();
    testKeyTracker();
    testFolderTools();
    testRealWatcher();
    return TEST_RESULT();
}
