#ifndef BLUETOOTH_PAIRING_H
#define BLUETOOTH_PAIRING_H

#include <string>
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <fstream>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include "../../src/runtime_log.h"

/**
 * BluetoothPairing - Gère l'appairage des appareils Bluetooth SPP
 * Utilise bluetoothctl pour scanner, trouver et appairer les appareils
 */
class BluetoothPairing {
public:
    struct BluetoothDevice {
        std::string address;
        std::string name;
        bool paired;
        bool connected;
    };

private:
    // Exécute une commande shell et retourne le résultat
    static std::string executeCommand(const std::string& command) {
        std::string result;
        FILE* pipe = popen(command.c_str(), "r");
        if (!pipe) {
            runtime_log::errorf("[Bluetooth] Erreur d'execution: %s", command.c_str());
            return "";
        }
        
        char buffer[256];
        while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
            result += buffer;
        }
        
        pclose(pipe);
        return result;
    }

    // Crée et exécute un script bash
    static std::string executeBashScript(const std::string& scriptContent, const std::vector<std::string>& args) {
        std::string scriptPath = "/tmp/bt_script_" + std::to_string(getpid()) + ".sh";
        
        std::ofstream script(scriptPath);
        if (!script.is_open()) {
            runtime_log::errorf("[Bluetooth] Impossible de creer le script: %s", scriptPath.c_str());
            return "";
        }
        
        script << "#!/bin/bash\n";
        script << scriptContent;
        script.close();
        
        chmod(scriptPath.c_str(), 0755);
        
        std::string cmd = scriptPath;
        for (const auto& arg : args) {
            cmd += " \"" + arg + "\"";
        }
        
        std::string result = executeCommand(cmd);
        unlink(scriptPath.c_str());
        return result;
    }

public:
    // Retourne true si bluetoothctl est disponible
    static bool isBluetoothAvailable() {
        std::string result = executeCommand("which bluetoothctl 2>&1");
        return !result.empty() && result.find("bluetoothctl") != std::string::npos;
    }

    // Liste les appareils Bluetooth appairés
    static std::vector<BluetoothDevice> listPairedDevices(bool verbose = false) {
        std::vector<BluetoothDevice> devices;
        
        std::string output = executeCommand("bluetoothctl paired-devices 2>&1");
        if (output.empty()) {
            if (verbose) {
                runtime_log::verbosef(verbose, "[Bluetooth] Aucun appareil Bluetooth trouve\n");
            }
            return devices;
        }
        
        std::istringstream iss(output);
        std::string line;
        
        while (std::getline(iss, line)) {
            if (line.find("Device ") == 0) {
                BluetoothDevice dev;
                // Format: "Device XX:XX:XX:XX:XX:XX Name"
                size_t spacePos = line.find(' ', 7);
                if (spacePos != std::string::npos) {
                    dev.address = line.substr(7, spacePos - 7);
                    dev.name = line.substr(spacePos + 1);
                    dev.paired = true;
                    
                    // Vérifier si connecté
                    std::string infoCmd = "bluetoothctl info " + dev.address + " 2>&1";
                    std::string infoOutput = executeCommand(infoCmd);
                    dev.connected = infoOutput.find("Connected: yes") != std::string::npos;
                    
                    devices.push_back(dev);
                }
            }
        }
        
        return devices;
    }

    // Cherche un appareil par nom (partiellement)
    static BluetoothDevice findDeviceByName(const std::string& nameHint = "", bool verbose = false) {
        auto devices = listPairedDevices(verbose);
        
        if (verbose) {
            runtime_log::verbosef(verbose, "[Bluetooth] Recherche de telecommande parmi %zu appareils Bluetooth...\n", devices.size());
            
            // Afficher tous les appareils détectés
            for (const auto& dev : devices) {
                runtime_log::verbosef(verbose,
                                      "[Bluetooth]    -> %s [%s] (%s)\n",
                                      dev.name.c_str(),
                                      dev.address.c_str(),
                                      dev.connected ? "CONNECTE" : "appaire");
            }
        }
        
        // D'abord, chercher par nameHint si fourni
        if (!nameHint.empty()) {
            for (const auto& dev : devices) {
                if (dev.name.find(nameHint) != std::string::npos) {
                    if (verbose) {
                        runtime_log::verbosef(verbose,
                                              "[Bluetooth] Telecommande trouvee (nom correspondant): %s [%s]\n",
                                              dev.name.c_str(),
                                              dev.address.c_str());
                    }
                    return dev;
                }
            }
        }
        
        // Chercher diverses télécommandes SPP génériques
        // Catégories de priorité décroissante:
        
        // 1. Télécommandes explicites
        static const std::vector<std::string> remote_keywords = {
            "TIK", "Remote", "RC", "Controller", "Control",
        };
        
        for (const auto& keyword : remote_keywords) {
            for (const auto& dev : devices) {
                if (dev.name.find(keyword) != std::string::npos) {
                    if (verbose) {
                        runtime_log::verbosef(verbose,
                                              "[Bluetooth] Telecommande detectee (categorie: Remote): %s [%s]\n",
                                              dev.name.c_str(),
                                              dev.address.c_str());
                    }
                    return dev;
                }
            }
        }
        
        // 2. Claviers Bluetooth (souvent des télécommandes)
        for (const auto& dev : devices) {
            if (dev.name.find("Keyboard") != std::string::npos ||
                dev.name.find("keyboard") != std::string::npos) {
                if (verbose) {
                    runtime_log::verbosef(verbose,
                                          "[Bluetooth] Telecommande detectee (categorie: Keyboard): %s [%s]\n",
                                          dev.name.c_str(),
                                          dev.address.c_str());
                }
                return dev;
            }
        }
        
        // 3. Appareils média/commande potentiels
        for (const auto& dev : devices) {
            if (dev.name.find("Media") != std::string::npos) {
                if (verbose) {
                    runtime_log::verbosef(verbose,
                                          "[Bluetooth] Telecommande detectee (categorie: Media): %s [%s]\n",
                                          dev.name.c_str(),
                                          dev.address.c_str());
                }
                return dev;
            }
        }
        
        // 4. Casques Bluetooth (peuvent avoir des boutons de contrôle)
        for (const auto& dev : devices) {
            if (dev.name.find("Headset") != std::string::npos ||
                dev.name.find("Headphone") != std::string::npos) {
                if (verbose) {
                    runtime_log::verbosef(verbose,
                                          "[Bluetooth] Casque avec controles possibles detecte: %s [%s]\n",
                                          dev.name.c_str(),
                                          dev.address.c_str());
                }
                return dev;
            }
        }
        
        // 5. Enceintes Bluetooth (peuvent avoir des boutons)
        for (const auto& dev : devices) {
            if (dev.name.find("Speaker") != std::string::npos) {
                if (verbose) {
                    runtime_log::verbosef(verbose,
                                          "[Bluetooth] Enceinte avec controles possibles detectee: %s [%s]\n",
                                          dev.name.c_str(),
                                          dev.address.c_str());
                }
                return dev;
            }
        }
        
        // En dernier recours, prendre le premier appareil connecté
        for (const auto& dev : devices) {
            if (dev.connected) {
                if (verbose) {
                    runtime_log::verbosef(verbose,
                                          "[Bluetooth] Utilisation de l'appareil connecte: %s [%s]\n",
                                          dev.name.c_str(),
                                          dev.address.c_str());
                }
                return dev;
            }
        }
        
        // Si aucun appareil connecté, prendre le premier appareil appairé
        if (!devices.empty()) {
            if (verbose) {
                runtime_log::verbosef(verbose,
                                      "[Bluetooth] Utilisation du premier appareil appaire: %s [%s]\n",
                                      devices[0].name.c_str(),
                                      devices[0].address.c_str());
            }
            return devices[0];
        }
        
        // Aucun appareil trouvé
        if (verbose) {
            runtime_log::verbosef(verbose, "[Bluetooth] Aucun appareil Bluetooth trouve\n");
        }
        return BluetoothDevice{"", "", false, false};
    }

    // Appaire un appareil
    static bool pairDevice(const std::string& address, bool verbose = false) {
        if (verbose) {
            runtime_log::verbosef(verbose, "[Bluetooth] Appairage de %s...\n", address.c_str());
        }
        
        std::string pairingScript = R"(#!/bin/bash
ADDRESS="$1"

{
    echo "agent NoInputNoOutput"
    sleep 0.5
    echo "default-agent"
    sleep 0.5
    echo "pair $ADDRESS"
    sleep 8
    echo "quit"
} | bluetoothctl 2>&1
)";
        
        std::string output = executeBashScript(pairingScript, {address});
        
        if (output.find("Pairing successful") != std::string::npos ||
            output.find("AlreadyExists") != std::string::npos ||
            output.find("Device already paired") != std::string::npos) {
            if (verbose) {
                runtime_log::verbosef(verbose, "[Bluetooth] Appairage reussi (ou deja appaire)\n");
            }
            return true;
        }
        
        runtime_log::warningf("[Bluetooth] Appairage echoue pour %s", address.c_str());
        return false;
    }

    // Connecte un appareil
    static bool connectDevice(const std::string& address, bool verbose = false) {
        if (verbose) {
            runtime_log::verbosef(verbose, "[Bluetooth] Connexion a %s...\n", address.c_str());
        }
        
        std::string cmd = "bluetoothctl connect " + address + " 2>&1";
        std::string output = executeCommand(cmd);
        
        if (output.find("Connection successful") != std::string::npos ||
            output.find("Already connected") != std::string::npos) {
            if (verbose) {
                runtime_log::verbosef(verbose, "[Bluetooth] Connexion etablie\n");
            }
            return true;
        }
        
        runtime_log::warningf("[Bluetooth] Connexion echouee pour %s", address.c_str());
        return false;
    }

    // Appairage silencieux d'une télécommande préférée (aucune sortie écran)
    static bool setupRemoteControlSilent(const std::string& preferredName) {
        if (preferredName.empty()) {
            return false;
        }
        if (!isBluetoothAvailable()) {
            return false;
        }

        auto devices = listPairedDevices(false);
        BluetoothDevice device{"", "", false, false};
        bool found = false;

        for (const auto& dev : devices) {
            if (dev.address == preferredName || dev.name == preferredName ||
                dev.name.find(preferredName) != std::string::npos) {
                device = dev;
                found = true;
                break;
            }
        }

        if (!found || device.address.empty()) {
            return false;
        }

        if (device.connected) {
            return true;
        }

        if (!pairDevice(device.address, false)) {
            return false;
        }

        // Connexion optionnelle : si elle échoue, on ne bloque pas le démarrage
        connectDevice(device.address, false);
        return true;
    }

    // Appaire et connecte automatiquement une télécommande
    static bool setupRemoteControl() {
        const bool verbose = runtime_log::isVerboseEnabled();
        runtime_log::verbosef(verbose, "\n");
        runtime_log::verbosef(verbose, "[Bluetooth] Appairage automatique telecommande Bluetooth\n\n");
        
        if (!isBluetoothAvailable()) {
            runtime_log::errorf("[Bluetooth] bluetoothctl non disponible");
            return false;
        }
        
        runtime_log::verbosef(verbose, "[Bluetooth] Bluetooth disponible\n");
        
        // Chercher une télécommande déjà appairée
        runtime_log::verbosef(verbose, "[Bluetooth] Recherche des telecommandes appairees...\n");
        auto device = findDeviceByName("TIK", verbose);  // Compatible avec TIK KEY, etc.
        
        if (device.address.empty()) {
            runtime_log::warningf("[Bluetooth] Aucune telecommande appairee trouvee");
            return false;
        }
        
        runtime_log::verbosef(verbose, "[Bluetooth] Appareil trouve:\n");
        runtime_log::verbosef(verbose, "[Bluetooth]    Nom: %s\n", device.name.c_str());
        runtime_log::verbosef(verbose, "[Bluetooth]    Adresse: %s\n", device.address.c_str());
        runtime_log::verbosef(verbose, "[Bluetooth]    Etat: %s\n", device.connected ? "CONNECTE" : "APPAIRE");
        
        // Si déjà connecté, on ne fait rien
        if (device.connected) {
            runtime_log::verbosef(verbose, "[Bluetooth] Appareil deja connecte\n");
            return true;
        }
        
        // Sinon, appairer et connecter
        if (!pairDevice(device.address, verbose)) {
            return false;
        }
        
        if (!connectDevice(device.address, verbose)) {
            runtime_log::warningf("[Bluetooth] Appairage reussi mais connexion echouee");
            // L'appairage s'est fait, on continue quand même
            return true;
        }
        
        runtime_log::verbosef(verbose, "\n");
        runtime_log::verbosef(verbose, "[Bluetooth] Telecommande appairee et connectee avec succes\n");
        runtime_log::verbosef(verbose, "[Bluetooth] Nom: %s\n", device.name.c_str());
        runtime_log::verbosef(verbose, "[Bluetooth] Adresse: %s\n", device.address.c_str());
        runtime_log::verbosef(verbose, "\n");
        
        return true;
    }
};

#endif // BLUETOOTH_PAIRING_H
