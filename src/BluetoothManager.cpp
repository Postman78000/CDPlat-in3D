#include "BluetoothManager.hpp"
#include "../core/platform.h"
#include "runtime_log.h"

#if CDP_HAS_BLUEZ
#include "../core/platform_paths.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <array>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <thread>
#include <chrono>

BluetoothManager::BluetoothManager() {
}

BluetoothManager::~BluetoothManager() {
}

std::string BluetoothManager::executeCommand(const std::string& command) {
    std::array<char, 128> buffer;
    std::string result;
    
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return "";
    }
    
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    
    pclose(pipe);
    return result;
}

std::string BluetoothManager::getCacheDir() {
    return cdp::pathToUtf8(cdp::cacheDir());
}

bool BluetoothManager::runBluetoothctl(const std::vector<std::string>& commands, std::string& output) {
    // Create temporary script
    std::string script = "#!/bin/bash\n";
    script += "bluetoothctl << EOF\n";
    for (const auto& cmd : commands) {
        script += cmd + "\n";
    }
    script += "EOF\n";
    
    std::string tempFile = "/tmp/bt_script_" + std::to_string(getpid()) + ".sh";
    std::ofstream scriptFile(tempFile);
    scriptFile << script;
    scriptFile.close();
    
    chmod(tempFile.c_str(), 0755);
    
    output = executeCommand(tempFile);
    
    unlink(tempFile.c_str());
    
    return !output.empty();
}

bool BluetoothManager::isBluetoothEnabled() {
    std::string output = executeCommand("bluetoothctl show 2>&1 | grep 'Powered: yes'");
    return !output.empty();
}

bool BluetoothManager::enableBluetooth() {
    std::string output;
    return runBluetoothctl({"power on"}, output);
}

bool BluetoothManager::disableBluetooth() {
    std::string output;
    return runBluetoothctl({"power off"}, output);
}

bool BluetoothManager::setPassiveInputPairingMode(bool enabled) {
    std::string output;
    bool ok = false;
    if (enabled) {
        ok = runBluetoothctl({
            "power on",
            "agent NoInputNoOutput",
            "default-agent",
            "pairable on",
            "discoverable on"
        }, output);
        if (ok) {
            runtime_log::verboseEnvf("[BluetoothManager][INPUT] passive pairing mode => ENABLED\n");
        } else {
            runtime_log::errorf("[BluetoothManager][INPUT] passive pairing mode => FAILED");
        }
    } else {
        ok = runBluetoothctl({
            "pairable off",
            "discoverable off"
        }, output);
        if (ok) {
            runtime_log::verboseEnvf("[BluetoothManager][INPUT] passive pairing mode => DISABLED\n");
        } else {
            runtime_log::errorf("[BluetoothManager][INPUT] passive pairing mode => DISABLE-FAILED");
        }
    }
    return ok;
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanDevices(int timeoutSeconds) {
    std::vector<BluetoothDevice> devices;

    if (timeoutSeconds <= 0) {
        timeoutSeconds = 8;
    }

    auto trim = [](const std::string& value) {
        const auto begin = value.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos) {
            return std::string();
        }
        const auto end = value.find_last_not_of(" \t\r\n");
        return value.substr(begin, end - begin + 1);
    };

    auto addParsedDevices = [this, &devices, &trim](const std::string& output) {
        std::istringstream stream(output);
        std::string line;

        while (std::getline(stream, line)) {
            // BlueZ output can be:
            // - "Device AA:BB:CC:DD:EE:FF Device Name"
            // - "[NEW] Device AA:BB:CC:DD:EE:FF Device Name"
            const size_t devicePos = line.find("Device ");
            if (devicePos == std::string::npos) {
                continue;
            }

            BluetoothDevice device;
            size_t addrStart = devicePos + 7; // After "Device "
            size_t addrEnd = line.find(' ', addrStart);

            if (addrEnd == std::string::npos) {
                continue;
            }

            device.address = line.substr(addrStart, addrEnd - addrStart);
            device.name = trim(line.substr(addrEnd + 1));
            device.paired = false;
            device.connected = false;

            // Check if already known in list
            bool exists = false;
            for (auto& existing : devices) {
                if (existing.address == device.address) {
                    // Keep best available name if previous one was empty/placeholder
                    if (!device.name.empty() && existing.name != device.name) {
                        existing.name = device.name;
                    }
                    exists = true;
                    break;
                }
            }
            if (exists) {
                continue;
            }

            // Check if paired
            std::string infoCmd = "bluetoothctl info " + device.address + " 2>&1 | grep 'Paired: yes'";
            if (!executeCommand(infoCmd).empty()) {
                device.paired = true;
            }

            // Check if connected
            infoCmd = "bluetoothctl info " + device.address + " 2>&1 | grep 'Connected: yes'";
            if (!executeCommand(infoCmd).empty()) {
                device.connected = true;
            }

            devices.push_back(device);
        }
    };

    // Robust scan sequence in a single bluetoothctl session.
    // Starting scan from a detached process (`scan on &`) can be unreliable
    // on recent BlueZ versions.
    std::string output;
    std::string scanScript =
        "bash -lc \"{ "
        "echo 'power on'; "
        "echo 'pairable on'; "
        "echo 'scan on'; "
        "sleep " + std::to_string(timeoutSeconds) + "; "
        "echo 'devices'; "
        "echo 'scan off'; "
        "} | bluetoothctl 2>&1\"";

    output = executeCommand(scanScript);
    addParsedDevices(output);

    // Merge with generic device list as fallback.
    output = executeCommand("bluetoothctl devices 2>&1");
    addParsedDevices(output);

    // BlueZ compatibility:
    // - modern: `bluetoothctl devices Paired`
    // - legacy: `bluetoothctl paired-devices`
    output = executeCommand("bluetoothctl devices Paired 2>&1");
    if (output.find("Invalid command") != std::string::npos ||
        output.find("not available") != std::string::npos) {
        output = executeCommand("bluetoothctl paired-devices 2>&1");
    }
    addParsedDevices(output);
    
    return devices;
}

static bool containsToken(const std::string& haystack, const std::string& needle) {
    std::string lowerHaystack = haystack;
    std::string lowerNeedle = needle;
    std::transform(lowerHaystack.begin(), lowerHaystack.end(), lowerHaystack.begin(), ::tolower);
    std::transform(lowerNeedle.begin(), lowerNeedle.end(), lowerNeedle.begin(), ::tolower);
    return lowerHaystack.find(lowerNeedle) != std::string::npos;
}

bool BluetoothManager::isInputDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string output = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (output.empty()) {
        return false;
    }

    const bool inputTyped = containsToken(output, "icon: input") ||
                            containsToken(output, "human interface device") ||
                            containsToken(output, "00001124");

    return inputTyped;
}

bool BluetoothManager::isAVRCPDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string output = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (output.empty()) {
        return false;
    }

    return containsToken(output, "0000110c") ||  // AVRCP Target
           containsToken(output, "0000110e") ||  // AVRCP Controller
           containsToken(output, "a/v remote control");
}

bool BluetoothManager::isSPPDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string output = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (output.empty()) {
        return false;
    }

    return containsToken(output, "00001101") ||
           containsToken(output, "serial port") ||
           containsToken(output, "serialport");
}

bool BluetoothManager::isOutputDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string output = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (output.empty()) {
        return false;
    }

    return containsToken(output, "audio sink") ||
           containsToken(output, "a2dp sink") ||
           containsToken(output, "0000110b") ||   // Audio Sink UUID
           containsToken(output, "headset") ||
           containsToken(output, "headphone") ||
           containsToken(output, "handsfree") ||
           containsToken(output, "00001108") ||   // Headset UUID
           containsToken(output, "0000111e");     // Handsfree UUID
}

bool BluetoothManager::isA2DPSinkDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string output = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (output.empty()) {
        return false;
    }

    return containsToken(output, "audio sink") ||
           containsToken(output, "a2dp sink") ||
           containsToken(output, "0000110b");
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanInputDevices(int timeoutSeconds) {
    std::vector<BluetoothDevice> devices = scanDevices(timeoutSeconds);
    std::vector<BluetoothDevice> inputs;

    for (const auto& device : devices) {
        if (isAVRCPDevice(device.address)) {
            inputs.push_back(device);
        }
    }

    return inputs;
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanSPPDevices(int timeoutSeconds) {
    std::vector<BluetoothDevice> devices = scanDevices(timeoutSeconds);
    std::vector<BluetoothDevice> sppDevices;

    runtime_log::verboseEnvf("[BluetoothManager][scanSPPDevices] discovered=%zu\n", devices.size());

    for (const auto& device : devices) {
        const bool spp = isSPPDevice(device.address);
        const bool input = isInputDevice(device.address);
        const bool output = isOutputDevice(device.address);
        const bool avrcp = isAVRCPDevice(device.address);

        runtime_log::verboseEnvf(
            "[BluetoothManager][scanSPPDevices] candidate name='%s' addr=%s paired=%s connected=%s spp=%s input=%s output=%s avrcp=%s\n",
            device.name.empty() ? "<sans-nom>" : device.name.c_str(),
            device.address.c_str(),
            device.paired ? "yes" : "no",
            device.connected ? "yes" : "no",
            spp ? "yes" : "no",
            input ? "yes" : "no",
            output ? "yes" : "no",
            avrcp ? "yes" : "no");

        if (!avrcp) {
            runtime_log::verboseEnvf("[BluetoothManager][scanSPPDevices] skip non-avrcp device addr=%s\n",
                                     device.address.c_str());
            continue;
        }

        runtime_log::verboseEnvf("[BluetoothManager][scanSPPDevices] keep avrcp device addr=%s\n",
                                 device.address.c_str());
        sppDevices.push_back(device);
    }

    if (sppDevices.empty()) {
        runtime_log::warningf("[BluetoothManager][scanSPPDevices] no AVRCP device detected, returning empty list");
    }

    runtime_log::verboseEnvf("[BluetoothManager][scanSPPDevices] result_count=%zu\n",
                             sppDevices.size());

    return sppDevices;
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanOutputDevices(int timeoutSeconds) {
    std::vector<BluetoothDevice> devices = scanDevices(timeoutSeconds);
    std::vector<BluetoothDevice> outputs;

    for (const auto& device : devices) {
        const bool output = isOutputDevice(device.address);
        const bool input = isInputDevice(device.address);

        if (output || (!output && !input)) {
            outputs.push_back(device);
        }
    }

    return outputs;
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::getPairedDevices() {
    std::vector<BluetoothDevice> devices;
    
    std::string output = executeCommand("bluetoothctl paired-devices 2>&1");
    
    std::istringstream stream(output);
    std::string line;
    
    while (std::getline(stream, line)) {
        if (line.find("Device ") == 0) {
            BluetoothDevice device;
            
            size_t addrStart = 7;
            size_t addrEnd = line.find(' ', addrStart);
            
            if (addrEnd != std::string::npos) {
                device.address = line.substr(addrStart, addrEnd - addrStart);
                device.name = line.substr(addrEnd + 1);
                device.paired = true;
                device.connected = false;
                
                // Check if connected
                std::string infoCmd = "bluetoothctl info " + device.address + " 2>&1 | grep 'Connected: yes'";
                if (!executeCommand(infoCmd).empty()) {
                    device.connected = true;
                }
                
                devices.push_back(device);
            }
        }
    }
    
    return devices;
}

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::getKnownDevices() {
    std::vector<BluetoothDevice> devices;

    std::string output = executeCommand("bluetoothctl devices 2>&1");

    std::istringstream stream(output);
    std::string line;

    while (std::getline(stream, line)) {
        if (line.find("Device ") != 0) {
            continue;
        }

        BluetoothDevice device;
        size_t addrStart = 7;
        size_t addrEnd = line.find(' ', addrStart);
        if (addrEnd == std::string::npos) {
            continue;
        }

        device.address = line.substr(addrStart, addrEnd - addrStart);
        device.name = line.substr(addrEnd + 1);
        device.paired = false;
        device.connected = false;

        const std::string info = executeCommand("bluetoothctl info " + device.address + " 2>&1");
        if (!info.empty()) {
            device.paired = containsToken(info, "paired: yes");
            device.connected = containsToken(info, "connected: yes");
        }

        devices.push_back(device);
    }

    return devices;
}

bool BluetoothManager::pairDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    enableBluetooth();

    const std::string preInfo = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (containsToken(preInfo, "paired: yes")) {
        std::string trustOutput;
        runBluetoothctl({"trust " + address}, trustOutput);
        runtime_log::verboseEnvf("[BluetoothManager] pair %s => OK (already paired)\n",
                     address.c_str());
        return true;
    }

    auto tryPair = [this, &address](bool removeBeforePair, std::string& output) {
        std::string script =
            "bash -lc \"{ "
            "echo 'power on'; "
            "echo 'agent NoInputNoOutput'; "
            "echo 'default-agent'; "
            "echo 'pairable on'; "
            "echo 'discoverable on'; "
            "echo 'scan on'; "
            "sleep 2; ";

        if (removeBeforePair) {
            script += "echo 'remove " + address + "'; sleep 1; ";
        }

        script +=
            "echo 'trust " + address + "'; "
            "echo 'pair " + address + "'; "
            "sleep 16; "
            "echo 'info " + address + "'; "
            "echo 'scan off'; "
            "echo 'quit'; "
            "} | timeout 35s bluetoothctl 2>&1\"";

        output = executeCommand(script);
        const bool success = !output.empty();
        if (!success) {
            return false;
        }

        const bool pairOk =
            containsToken(output, "pairing successful") ||
            containsToken(output, "already paired") ||
            containsToken(output, "alreadyexists") ||
            containsToken(output, "paired: yes");
        return pairOk;
    };

    std::string attemptOutput;
    bool pairOk = tryPair(false, attemptOutput);

    if (!pairOk) {
        runtime_log::warningf("[BluetoothManager] pair %s first attempt failed, retry with remove",
                      address.c_str());
        pairOk = tryPair(true, attemptOutput);
    }

    if (!pairOk) {
        const std::string postInfo = executeCommand("bluetoothctl info " + address + " 2>&1");
        if (containsToken(postInfo, "paired: yes")) {
            runtime_log::verboseEnvf("[BluetoothManager] pair %s => OK (verified by info)\n",
                                     address.c_str());
            std::string trustOutput;
            runBluetoothctl({"trust " + address}, trustOutput);
            return true;
        }
    }

    if (pairOk) {
        std::string trustOutput;
        runBluetoothctl({"trust " + address}, trustOutput);
    } else {
        if (!attemptOutput.empty()) {
            runtime_log::errorf("[BluetoothManager] pair %s diagnostic:\n%s",
                                address.c_str(),
                                attemptOutput.c_str());
        }
    }

    if (pairOk) {
        runtime_log::verboseEnvf("[BluetoothManager] pair %s => OK\n", address.c_str());
    } else {
        runtime_log::errorf("[BluetoothManager] pair %s => FAIL", address.c_str());
    }

    return pairOk;
}

bool BluetoothManager::connectDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const std::string preInfo = executeCommand("bluetoothctl info " + address + " 2>&1");
    if (containsToken(preInfo, "connected: yes")) {
        runtime_log::verboseEnvf("[BluetoothManager] connect %s => OK (already connected)\n",
                     address.c_str());
        return true;
    }

    std::string output = executeCommand("bluetoothctl connect " + address + " 2>&1");
    bool success = !output.empty();

    bool connectOk = success && (
        containsToken(output, "connection successful") ||
        containsToken(output, "already connected")
    );

    if (!connectOk) {
        const std::string sessionCmd =
            "bash -lc \"{ "
            "echo 'power on'; "
            "echo 'connect " + address + "'; "
            "sleep 4; "
            "echo 'info " + address + "'; "
            "echo 'quit'; "
            "} | timeout 20s bluetoothctl 2>&1\"";
        output = executeCommand(sessionCmd);
        success = !output.empty();
        connectOk = success && (
            containsToken(output, "connection successful") ||
            containsToken(output, "already connected") ||
            containsToken(output, "connected: yes")
        );
    }

    if (!connectOk) {
        const std::string postInfo = executeCommand("bluetoothctl info " + address + " 2>&1");
        connectOk = containsToken(postInfo, "connected: yes");
    }

    if (connectOk) {
        runtime_log::verboseEnvf("[BluetoothManager] connect %s => OK\n", address.c_str());
    } else {
        runtime_log::errorf("[BluetoothManager] connect %s => FAIL", address.c_str());
    }

    return connectOk;
}

bool BluetoothManager::pairOutputDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    const bool pairOk = pairDevice(address);
    if (!pairOk) {
        runtime_log::errorf("[BluetoothManager][A2DP] pair output %s => FAIL (pairing failed)",
                    address.c_str());
        return false;
    }

    // Some stacks publish UUID/service details slightly after pairing.
    bool a2dpSink = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (isA2DPSinkDevice(address)) {
            a2dpSink = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(700));
    }

    if (!a2dpSink) {
        runtime_log::errorf("[BluetoothManager][A2DP] pair output %s => FAIL (no A2DP Sink profile)",
                    address.c_str());
        return false;
    }

        runtime_log::verboseEnvf("[BluetoothManager][A2DP] pair output %s => OK\n", address.c_str());
    return true;
}

bool BluetoothManager::connectOutputDevice(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    if (!isA2DPSinkDevice(address)) {
        runtime_log::errorf("[BluetoothManager][A2DP] connect output %s => FAIL (not A2DP Sink)",
                            address.c_str());
        return false;
    }

    const bool connectOk = connectDevice(address);
    if (connectOk) {
        runtime_log::verboseEnvf("[BluetoothManager][A2DP] connect output %s => OK\n", address.c_str());
    } else {
        runtime_log::errorf("[BluetoothManager][A2DP] connect output %s => FAIL", address.c_str());
    }
    return connectOk;
}

bool BluetoothManager::acceptIncomingPairingWithPin(const std::string& address, const std::string& pinCode) {
    if (address.empty()) {
        return false;
    }

    std::string sanitizedPin;
    sanitizedPin.reserve(pinCode.size());
    for (char c : pinCode) {
        if (std::isdigit(static_cast<unsigned char>(c))) {
            sanitizedPin.push_back(c);
        }
    }

    if (sanitizedPin.size() != 6) {
        runtime_log::errorf("[BluetoothManager][INPUT] reject PIN pairing for %s: invalid pin length=%zu",
                    address.c_str(),
                    sanitizedPin.size());
        return false;
    }

    enableBluetooth();

    const std::string sessionCmd =
        "bash -lc \"{ "
        "echo 'power on'; "
        "echo 'agent KeyboardDisplay'; "
        "echo 'default-agent'; "
        "echo 'pairable on'; "
        "echo 'discoverable on'; "
        "echo 'trust " + address + "'; "
        "echo 'pair " + address + "'; "
        "sleep 2; "
        "echo '" + sanitizedPin + "'; "
        "sleep 6; "
        "echo 'connect " + address + "'; "
        "sleep 4; "
        "echo 'info " + address + "'; "
        "echo 'quit'; "
        "} | timeout 35s bluetoothctl 2>&1\"";

    const std::string output = executeCommand(sessionCmd);
    const bool pairOk = containsToken(output, "paired: yes") ||
                        containsToken(output, "pairing successful") ||
                        containsToken(output, "already paired");
    const bool connectOk = containsToken(output, "connected: yes") ||
                           containsToken(output, "connection successful") ||
                           containsToken(output, "already connected");

    if (pairOk || connectOk) {
        runtime_log::verboseEnvf("[BluetoothManager][INPUT] accept incoming with pin %s => pair=%s connect=%s\n",
                                 address.c_str(),
                                 pairOk ? "OK" : "FAIL",
                                 connectOk ? "OK" : "FAIL");
    } else {
        runtime_log::errorf("[BluetoothManager][INPUT] accept incoming with pin %s => pair=FAIL connect=FAIL",
                            address.c_str());
    }

    return pairOk || connectOk;
}

bool BluetoothManager::acceptIncomingPairingNoScan(const std::string& address) {
    if (address.empty()) {
        return false;
    }

    enableBluetooth();

    const std::string sessionCmd =
        "bash -lc \"{ "
        "echo 'power on'; "
        "echo 'agent NoInputNoOutput'; "
        "echo 'default-agent'; "
        "echo 'pairable on'; "
        "echo 'discoverable on'; "
        "echo 'trust " + address + "'; "
        "echo 'pair " + address + "'; "
        "sleep 6; "
        "echo 'connect " + address + "'; "
        "sleep 4; "
        "echo 'info " + address + "'; "
        "echo 'quit'; "
        "} | timeout 25s bluetoothctl 2>&1\"";

    const std::string output = executeCommand(sessionCmd);
    const bool pairOk = containsToken(output, "paired: yes") ||
                        containsToken(output, "pairing successful") ||
                        containsToken(output, "already paired");
    const bool connectOk = containsToken(output, "connected: yes") ||
                           containsToken(output, "connection successful") ||
                           containsToken(output, "already connected");

    if (pairOk || connectOk) {
        runtime_log::verboseEnvf("[BluetoothManager][INPUT] accept incoming %s => pair=%s connect=%s\n",
                                 address.c_str(),
                                 pairOk ? "OK" : "FAIL",
                                 connectOk ? "OK" : "FAIL");
    } else {
        runtime_log::errorf("[BluetoothManager][INPUT] accept incoming %s => pair=FAIL connect=FAIL",
                            address.c_str());
    }

    return pairOk || connectOk;
}

bool BluetoothManager::disconnectDevice(const std::string& address) {
    std::string output;
    return runBluetoothctl({"disconnect " + address}, output);
}

bool BluetoothManager::savePreferredDevice(const std::string& address) {
    std::string filePath = getCacheDir() + "/bluetooth_device.txt";
    
    std::ofstream file(filePath);
    if (!file.is_open()) {
        return false;
    }
    
    file << address << std::endl;
    file.close();
    
    return true;
}

std::string BluetoothManager::loadPreferredDevice() {
    std::string filePath = getCacheDir() + "/bluetooth_device.txt";
    
    std::ifstream file(filePath);
    if (!file.is_open()) {
        return "";
    }
    
    std::string address;
    std::getline(file, address);
    file.close();
    
    return address;
}

#else // !CDP_HAS_BLUEZ : Bluetooth indisponible sur cette plateforme

BluetoothManager::BluetoothManager() {
    runtime_log::verboseEnvf("[Bluetooth] indisponible dans cette version\n");
}
BluetoothManager::~BluetoothManager() = default;

std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanDevices(int) { return {}; }
std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanInputDevices(int) { return {}; }
std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanSPPDevices(int) { return {}; }
std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::scanOutputDevices(int) { return {}; }
std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::getPairedDevices() { return {}; }
std::vector<BluetoothManager::BluetoothDevice> BluetoothManager::getKnownDevices() { return {}; }
bool BluetoothManager::pairDevice(const std::string&) { return false; }
bool BluetoothManager::connectDevice(const std::string&) { return false; }
bool BluetoothManager::pairOutputDevice(const std::string&) { return false; }
bool BluetoothManager::connectOutputDevice(const std::string&) { return false; }
bool BluetoothManager::acceptIncomingPairingNoScan(const std::string&) { return false; }
bool BluetoothManager::acceptIncomingPairingWithPin(const std::string&, const std::string&) { return false; }
bool BluetoothManager::disconnectDevice(const std::string&) { return false; }
bool BluetoothManager::isBluetoothEnabled() { return false; }
bool BluetoothManager::enableBluetooth() { return false; }
bool BluetoothManager::disableBluetooth() { return false; }
bool BluetoothManager::setPassiveInputPairingMode(bool) { return false; }
bool BluetoothManager::savePreferredDevice(const std::string&) { return false; }
std::string BluetoothManager::loadPreferredDevice() { return {}; }

#endif // CDP_HAS_BLUEZ
