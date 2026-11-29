#ifndef BLUETOOTH_MANAGER_HPP
#define BLUETOOTH_MANAGER_HPP

#include <string>
#include <vector>
#include <memory>
#include <functional>

/**
 * BluetoothManager - Gestion des appareils Bluetooth via BlueZ
 */
class BluetoothManager {
public:
    struct BluetoothDevice {
        std::string name;
        std::string address;  // MAC address
        bool paired;
        bool connected;
    };

    BluetoothManager();
    ~BluetoothManager();

    // Scanner les appareils Bluetooth à portée
    std::vector<BluetoothDevice> scanDevices(int timeoutSeconds = 10);

    // Scanner les appareils Bluetooth de type input (télécommandes SPP)
    std::vector<BluetoothDevice> scanInputDevices(int timeoutSeconds = 10);

    // Scanner les appareils Bluetooth de type SPP (Serial Port Profile)
    std::vector<BluetoothDevice> scanSPPDevices(int timeoutSeconds = 10);

    // Scanner les appareils Bluetooth de type output (enceintes, casques)
    std::vector<BluetoothDevice> scanOutputDevices(int timeoutSeconds = 10);
    
    // Appairer avec un appareil
    bool pairDevice(const std::string& address);
    
    // Se connecter à un appareil
    bool connectDevice(const std::string& address);

    // Appairer/connecter un périphérique de sortie audio (profil A2DP standard)
    bool pairOutputDevice(const std::string& address);
    bool connectOutputDevice(const std::string& address);

    // Accepter une demande d'appairage entrante sans scan actif
    bool acceptIncomingPairingNoScan(const std::string& address);

    // Accepter une demande d'appairage entrante avec code PIN utilisateur (6 chiffres)
    bool acceptIncomingPairingWithPin(const std::string& address, const std::string& pinCode);
    
    // Se déconnecter
    bool disconnectDevice(const std::string& address);
    
    // Vérifier si Bluetooth est activé
    bool isBluetoothEnabled();
    
    // Activer/désactiver Bluetooth
    bool enableBluetooth();
    bool disableBluetooth();

    // Activer/désactiver la fenêtre d'appairage passive input (sans scan)
    bool setPassiveInputPairingMode(bool enabled);
    
    // Sauvegarder l'appareil préféré
    bool savePreferredDevice(const std::string& address);
    
    // Charger l'appareil préféré
    std::string loadPreferredDevice();
    
    // Obtenir la liste des appareils appairés
    std::vector<BluetoothDevice> getPairedDevices();

    // Lister les appareils connus de BlueZ (sans scan actif)
    std::vector<BluetoothDevice> getKnownDevices();

private:
    std::string executeCommand(const std::string& command);
    std::string getCacheDir();
    bool runBluetoothctl(const std::vector<std::string>& commands, std::string& output);
    bool isInputDevice(const std::string& address);
    bool isAVRCPDevice(const std::string& address);
    bool isSPPDevice(const std::string& address);
    bool isOutputDevice(const std::string& address);
    bool isA2DPSinkDevice(const std::string& address);
};

#endif // BLUETOOTH_MANAGER_HPP
