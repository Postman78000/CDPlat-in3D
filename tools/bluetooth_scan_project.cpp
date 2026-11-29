#include "BluetoothManager.hpp"
#include <cstdlib>
#include <iostream>

int main(int argc, char** argv) {
    int timeout = 8;
    if (argc > 1) {
        timeout = std::atoi(argv[1]);
        if (timeout <= 0) {
            timeout = 8;
        }
    }

    BluetoothManager bt;
    if (!bt.isBluetoothEnabled()) {
        std::cerr << "Bluetooth is disabled. Attempting to enable...\n";
        if (!bt.enableBluetooth()) {
            std::cerr << "Failed to enable Bluetooth.\n";
            return 1;
        }
    }

    auto devices = bt.scanDevices(timeout);
    if (devices.empty()) {
        std::cout << "No devices found.\n";
        return 0;
    }

    std::cout << "Found " << devices.size() << " device(s):\n";
    for (const auto& dev : devices) {
        std::cout << "- " << dev.address << "  " << dev.name;
        if (dev.paired) {
            std::cout << "  [paired]";
        }
        if (dev.connected) {
            std::cout << "  [connected]";
        }
        std::cout << "\n";
    }

    return 0;
}
