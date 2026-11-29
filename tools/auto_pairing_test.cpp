#include "../src/BluetoothManager.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <linux/input.h>
#include <poll.h>
#include <pwd.h>
#include <regex>
#include <set>
#include <string>
#include <sys/stat.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <vector>

using json = nlohmann::json;

namespace {
std::atomic<bool> g_running{true};

struct PreferredInput {
    std::string address;
    std::string name;
};

struct InputSource {
    std::string path;
    std::string name;
    int fd{-1};
};

std::string executeCommand(const std::string& command) {
    std::array<char, 256> buffer{};
    std::string result;

    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return result;
    }

    while (fgets(buffer.data(), static_cast<int>(buffer.size()), pipe) != nullptr) {
        result += buffer.data();
    }

    pclose(pipe);
    return result;
}

void onSignal(int) {
    g_running.store(false);
}

std::string getCachePath() {
    auto resolveHome = []() -> std::string {
        const char* sudoUser = getenv("SUDO_USER");
        if (sudoUser && sudoUser[0] != '\0') {
            passwd* pw = getpwnam(sudoUser);
            if (pw && pw->pw_dir && pw->pw_dir[0] != '\0') {
                return std::string(pw->pw_dir);
            }
        }

        const char* home = getenv("HOME");
        if (home && home[0] != '\0') {
            return std::string(home);
        }

        passwd* pw = getpwuid(getuid());
        if (pw && pw->pw_dir && pw->pw_dir[0] != '\0') {
            return std::string(pw->pw_dir);
        }

        return std::string();
    };

    const std::string home = resolveHome();
    if (home.empty()) {
        return std::string();
    }

    return home + "/.cache/interface-lcd/preferred_devices.json";
}

json loadCacheJson() {
    const std::string path = getCachePath();
    if (path.empty()) {
        return json::object();
    }

    std::ifstream in(path);
    if (!in.is_open()) {
        return json::object();
    }

    try {
        json data;
        in >> data;
        if (data.is_object()) {
            return data;
        }
    } catch (const json::exception&) {
    }
    return json::object();
}

bool saveCacheJson(const json& data) {
    const std::string path = getCachePath();
    if (path.empty()) {
        return false;
    }

    const auto slashPos = path.rfind('/');
    if (slashPos == std::string::npos) {
        return false;
    }

    const std::string cacheDir = path.substr(0, slashPos);
    const auto parentSlashPos = cacheDir.rfind('/');
    if (parentSlashPos == std::string::npos) {
        return false;
    }
    const std::string cacheParent = cacheDir.substr(0, parentSlashPos);

    struct stat st = {};
    if (stat(cacheParent.c_str(), &st) != 0) {
        mkdir(cacheParent.c_str(), 0755);
    }
    if (stat(cacheDir.c_str(), &st) != 0) {
        mkdir(cacheDir.c_str(), 0755);
    }

    std::ofstream out(path, std::ios::trunc);
    if (!out.is_open()) {
        std::cerr << "[auto_pairing_test] Unable to open cache file for write: " << path << "\n";
        return false;
    }
    out << data.dump(2) << "\n";
    return true;
}

PreferredInput loadPreferredInput() {
    PreferredInput preferred;
    const json data = loadCacheJson();
    if (!data.is_object()) {
        return preferred;
    }

    if (data.contains("input") && data["input"].is_string()) {
        preferred.address = data["input"].get<std::string>();
    }
    if (data.contains("input_name") && data["input_name"].is_string()) {
        preferred.name = data["input_name"].get<std::string>();
    }
    return preferred;
}

std::string loadPreferredOutput() {
    const json data = loadCacheJson();
    if (!data.is_object() || !data.contains("output") || !data["output"].is_string()) {
        return std::string();
    }
    return data["output"].get<std::string>();
}

bool savePreferredInput(const std::string& address, const std::string& name) {
    if (address.empty()) {
        return false;
    }

    json data = loadCacheJson();
    data["input"] = address;
    if (!name.empty()) {
        data["input_name"] = name;
    }
    return saveCacheJson(data);
}

bool savePreferredOutput(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    json data = loadCacheJson();
    data["output"] = address;
    return saveCacheJson(data);
}

bool autoPairAndConnect(BluetoothManager& bt, const std::string& address, const std::string& label) {
    if (address.empty()) {
        std::cerr << "[auto_pairing_test] Missing preferred " << label << " address in cache.\n";
        return false;
    }

    std::cout << "[auto_pairing_test] Auto pair/connect " << label << " device: " << address << "\n";
    const bool pairOk = bt.pairDevice(address);
    const bool connectOk = bt.connectDevice(address);

    std::cout << "[auto_pairing_test] pair=" << (pairOk ? "OK" : "FAIL")
              << " connect=" << (connectOk ? "OK" : "FAIL") << "\n";
    return connectOk;
}

template <typename DeviceT>
void printDeviceList(const std::vector<DeviceT>& devices, const char* title) {
    std::cout << "[auto_pairing_test] " << title << " found " << devices.size() << " device(s)\n";
    for (size_t i = 0; i < devices.size(); ++i) {
        std::cout << "  [" << i << "] " << devices[i].address << "  " << devices[i].name
                  << " paired=" << (devices[i].paired ? "yes" : "no")
                  << " connected=" << (devices[i].connected ? "yes" : "no") << "\n";
    }
}

int askDeviceIndex(size_t maxSize) {
    if (maxSize == 0) {
        return -1;
    }

    std::cout << "[auto_pairing_test] Choose device index (0-" << (maxSize - 1) << "): ";
    std::string line;
    std::getline(std::cin, line);
    if (line.empty()) {
        return -1;
    }

    try {
        const int value = std::stoi(line);
        if (value < 0 || static_cast<size_t>(value) >= maxSize) {
            return -1;
        }
        return value;
    } catch (...) {
        return -1;
    }
}

void printUsage() {
    std::cout << "Usage: auto_pairing_test --type <0|1|2|3|4>\n"
              << "  --type 0 : attente d'appairage d'une télécommande puis écoute des touches\n"
              << "  --type 1 : appairage automatique de l'appareil d'entrée préféré\n"
              << "  --type 2 : liste input, choix utilisateur, enregistrement cache input\n"
              << "  --type 3 : appairage automatique de l'appareil de sortie préféré\n"
              << "  --type 4 : liste output, choix utilisateur, enregistrement cache output\n";
}

int parseType(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--type" && i + 1 < argc) {
            try {
                return std::stoi(argv[i + 1]);
            } catch (...) {
                return -1;
            }
        }
    }

    return -1;
}

std::vector<InputSource> openInputEventSources() {
    std::vector<InputSource> result;

    DIR* dir = opendir("/dev/input");
    if (!dir) {
        return result;
    }

    dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        std::string name = entry->d_name;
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

        result.push_back(source);
    }

    closedir(dir);
    return result;
}

void closeInputSources(std::vector<InputSource>& sources) {
    for (auto& source : sources) {
        if (source.fd >= 0) {
            close(source.fd);
            source.fd = -1;
        }
    }
}

std::string keyStateToString(int value) {
    if (value == 1) return "PRESS";
    if (value == 0) return "RELEASE";
    if (value == 2) return "REPEAT";
    return "UNKNOWN";
}

std::string extractAddress(const std::string& text) {
    static const std::regex addressPattern("([0-9A-F]{2}(:[0-9A-F]{2}){5})");
    std::smatch match;
    if (std::regex_search(text, match, addressPattern)) {
        return match[1].str();
    }
    return std::string();
}

bool waitForRemotePairing(BluetoothManager& bt, std::string& pairedAddress, std::string& pairedName) {
    std::set<std::string> beforePaired;
    for (const auto& device : bt.getPairedDevices()) {
        beforePaired.insert(device.address);
    }

    constexpr int waitSeconds = 120;
    const int timeoutSeconds = waitSeconds + 20;

    std::cout << "[auto_pairing_test] Waiting for remote pairing for up to "
              << waitSeconds << " seconds...\n";
    std::cout << "[auto_pairing_test] Put the remote in pairing mode now.\n";

    const std::string command =
        "bash -lc \"{ "
        "echo 'power on'; "
        "echo 'agent NoInputNoOutput'; "
        "echo 'default-agent'; "
        "echo 'pairable on'; "
        "echo 'discoverable on'; "
        "echo 'scan on'; "
        "sleep " + std::to_string(waitSeconds) + "; "
        "echo 'scan off'; "
        "echo 'paired-devices'; "
        "echo 'quit'; "
        "} | timeout " + std::to_string(timeoutSeconds) + "s bluetoothctl 2>&1\"";

    const std::string output = executeCommand(command);

    std::vector<std::string> seenAddresses;
    std::set<std::string> seenUnique;
    std::istringstream stream(output);
    std::string line;
    while (std::getline(stream, line)) {
        const std::string address = extractAddress(line);
        if (!address.empty() && seenUnique.insert(address).second) {
            seenAddresses.push_back(address);
        }
    }

    for (auto it = seenAddresses.rbegin(); it != seenAddresses.rend(); ++it) {
        if (beforePaired.count(*it) == 0) {
            pairedAddress = *it;
            break;
        }
    }

    if (pairedAddress.empty()) {
        for (const auto& device : bt.getPairedDevices()) {
            if (beforePaired.count(device.address) == 0) {
                pairedAddress = device.address;
                pairedName = device.name;
                break;
            }
        }
    }

    if (pairedAddress.empty()) {
        return false;
    }

    const auto scannedInputs = bt.scanSPPDevices(3);
    for (const auto& device : scannedInputs) {
        if (device.address == pairedAddress) {
            if (pairedName.empty()) {
                pairedName = device.name;
            }
            break;
        }
    }

    if (pairedName.empty()) {
        pairedName = "Remote";
    }

    return true;
}

bool setBluetoothTestAlias(const std::string& alias) {
    if (alias.empty()) {
        return false;
    }

    const std::string restartAndNameCmd =
        "bash -lc \"if command -v systemctl >/dev/null 2>&1; then "
        "systemctl restart bluetooth >/dev/null 2>&1 || true; "
        "fi; "
        "if command -v btmgmt >/dev/null 2>&1; then "
        "btmgmt -i hci0 power off >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 name \\\"" + alias + "\\\" >/dev/null 2>&1 || true; "
        "btmgmt -i hci0 power on >/dev/null 2>&1 || true; "
        "fi; "
        "if command -v hciconfig >/dev/null 2>&1; then "
        "hciconfig hci0 down >/dev/null 2>&1 || true; "
        "hciconfig hci0 name \\\"" + alias + "\\\" >/dev/null 2>&1 || true; "
        "hciconfig hci0 up >/dev/null 2>&1 || true; "
        "fi\"";
    executeCommand(restartAndNameCmd);

    const std::string bluetoothctlCmd =
        "bash -lc \"{ "
        "echo 'power on'; "
        "echo 'pairable on'; "
        "echo 'discoverable on'; "
        "echo 'discoverable-timeout 0'; "
        "echo 'system-alias " + alias + "'; "
        "echo 'show'; "
        "echo 'quit'; "
        "} | bluetoothctl 2>&1\"";
    const std::string bluetoothctlOutput = executeCommand(bluetoothctlCmd);

    const std::string btmgmtInfo =
        executeCommand("bash -lc \"btmgmt -i hci0 info 2>/dev/null || true\"");

    const std::string verifyOutput = executeCommand("bluetoothctl show 2>&1");
    const bool aliasOk = verifyOutput.find("Alias: " + alias) != std::string::npos;
    const bool nameOk = verifyOutput.find("Name: " + alias) != std::string::npos;
    const bool controllerNameOk = btmgmtInfo.find("name " + alias) != std::string::npos;

    if (!aliasOk || (!nameOk && !controllerNameOk)) {
        std::cerr << "[auto_pairing_test] bluetoothctl show:\n" << verifyOutput << "\n";
        if (!btmgmtInfo.empty()) {
            std::cerr << "[auto_pairing_test] btmgmt info:\n" << btmgmtInfo << "\n";
        }
    }

    return (aliasOk && (nameOk || controllerNameOk)) ||
           bluetoothctlOutput.find("Alias: " + alias) != std::string::npos;
}

void listenRemoteEvents(const std::string& preferredName) {
    auto sources = openInputEventSources();
    if (sources.empty()) {
        std::cerr << "[auto_pairing_test] No readable /dev/input/event* source (try sudo).\n";
        return;
    }

    if (!preferredName.empty()) {
        std::stable_sort(sources.begin(), sources.end(), [&preferredName](const InputSource& a, const InputSource& b) {
            const bool aMatch = a.name.find(preferredName) != std::string::npos;
            const bool bMatch = b.name.find(preferredName) != std::string::npos;
            return aMatch && !bMatch;
        });
    }

    std::cout << "[auto_pairing_test] Listening for remote key events (Ctrl+C to stop)\n";
    for (const auto& source : sources) {
        std::cout << "  source: " << source.path << " name='" << source.name << "'\n";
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

    while (g_running.load()) {
        const int ready = poll(fds.data(), static_cast<nfds_t>(fds.size()), 1000);
        if (ready <= 0) {
            continue;
        }

        for (size_t index = 0; index < fds.size(); ++index) {
            if ((fds[index].revents & POLLIN) == 0) {
                continue;
            }

            input_event event{};
            while (read(fds[index].fd, &event, sizeof(event)) == static_cast<ssize_t>(sizeof(event))) {
                if (event.type == EV_KEY) {
                    std::cout << "[REMOTE] "
                              << sources[index].name
                              << " code=" << event.code
                              << " state=" << keyStateToString(event.value)
                              << "(" << event.value << ")\n";
                }
            }
        }
    }

    closeInputSources(sources);
}
}

int main(int argc, char** argv) {
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);

    const int testType = parseType(argc, argv);
    if (testType < 0 || testType > 4) {
        printUsage();
        return 1;
    }

    std::cout << "[auto_pairing_test] Start (type=" << testType << ")\n";

    BluetoothManager bt;
    bt.enableBluetooth();

    constexpr const char* kTestAlias = "TEST CDPLAYER";
    if (setBluetoothTestAlias(kTestAlias)) {
        std::cout << "[auto_pairing_test] Bluetooth alias set to '" << kTestAlias << "'\n";
    } else {
        std::cerr << "[auto_pairing_test] Warning: unable to confirm Bluetooth alias '"
                  << kTestAlias << "'\n";
    }

    if (testType == 0) {
        std::string pairedAddress;
        std::string pairedName;
        if (!waitForRemotePairing(bt, pairedAddress, pairedName)) {
            std::cerr << "[auto_pairing_test] No remote paired during waiting window.\n";
            return 6;
        }

        std::cout << "[auto_pairing_test] Paired remote: "
                  << pairedAddress << " (" << pairedName << ")\n";

        if (!savePreferredInput(pairedAddress, pairedName)) {
            std::cerr << "[auto_pairing_test] Failed to save paired remote in cache.\n";
            return 5;
        }

        if (!bt.connectDevice(pairedAddress)) {
            std::cerr << "[auto_pairing_test] Failed to connect paired remote.\n";
            return 2;
        }

        listenRemoteEvents(pairedName);
        return 0;
    }

    if (testType == 1) {
        const PreferredInput preferred = loadPreferredInput();
        std::cout << "[auto_pairing_test] Cache input address: "
                  << (preferred.address.empty() ? "<none>" : preferred.address) << "\n";
        std::cout << "[auto_pairing_test] Cache input name   : "
                  << (preferred.name.empty() ? "<none>" : preferred.name) << "\n";

        if (!autoPairAndConnect(bt, preferred.address, "input")) {
            return 2;
        }
        listenRemoteEvents(preferred.name);
        return 0;
    }

    if (testType == 2) {
        const auto devices = bt.scanSPPDevices(10);
        printDeviceList(devices, "Input scan");
        if (devices.empty()) {
            std::cerr << "[auto_pairing_test] No input device found.\n";
            return 3;
        }

        const int index = askDeviceIndex(devices.size());
        if (index < 0) {
            std::cerr << "[auto_pairing_test] Invalid selection.\n";
            return 4;
        }

        if (!savePreferredInput(devices[static_cast<size_t>(index)].address,
                                devices[static_cast<size_t>(index)].name)) {
            std::cerr << "[auto_pairing_test] Failed to save preferred input in cache.\n";
            return 5;
        }

        std::cout << "[auto_pairing_test] Saved preferred input: "
                  << devices[static_cast<size_t>(index)].address
                  << " (" << devices[static_cast<size_t>(index)].name << ")\n";
        return 0;
    }

    if (testType == 3) {
        const std::string output = loadPreferredOutput();
        std::cout << "[auto_pairing_test] Cache output address: "
                  << (output.empty() ? "<none>" : output) << "\n";

        if (!autoPairAndConnect(bt, output, "output")) {
            return 2;
        }
        return 0;
    }

    const auto devices = bt.scanOutputDevices(10);
    printDeviceList(devices, "Output scan");
    if (devices.empty()) {
        std::cerr << "[auto_pairing_test] No output device found.\n";
        return 3;
    }

    const int index = askDeviceIndex(devices.size());
    if (index < 0) {
        std::cerr << "[auto_pairing_test] Invalid selection.\n";
        return 4;
    }

    if (!savePreferredOutput(devices[static_cast<size_t>(index)].address)) {
        std::cerr << "[auto_pairing_test] Failed to save preferred output in cache.\n";
        return 5;
    }

    std::cout << "[auto_pairing_test] Saved preferred output: "
              << devices[static_cast<size_t>(index)].address
              << " (" << devices[static_cast<size_t>(index)].name << ")\n";
    return 0;
}
