#include "wifi.h"

#include "platform_paths.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace cdp::wifi {
namespace {

namespace fs = std::filesystem;

// Les variables servent aux essais hors Raspberry
std::string setting(const char* name, const char* fallback) {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}

std::string hexadecimal(const std::string& text) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (const unsigned char c : text) {
        out += digits[c >> 4];
        out += digits[c & 15];
    }
    return out;
}

// Commandes fixes : aucun texte venu du réseau ni de la saisie n'y entre
std::string run(const std::string& command) {
    std::string out;
#ifndef _WIN32
    if (FILE* pipe = ::popen(command.c_str(), "r")) {
        char buffer[512];
        size_t read = 0;
        while ((read = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
            out.append(buffer, read);
        }
        ::pclose(pipe);
    }
#else
    (void)command;
#endif
    return out;
}

std::string cli(const char* command) {
    return run(setting("CDPLAT_IN3D_WPA_CLI", "wpa_cli -p /run/wpa_supplicant -i wlan0") + " " + command +
               " 2>/dev/null");
}

void apply() {
    run(setting("CDPLAT_IN3D_WIFI_APPLY", "/usr/sbin/cdplat-network wifi") + " >/dev/null 2>&1");
}

// Fichier lisible du seul programme, complet avant de remplacer l'ancien
bool write(const fs::path& file, const std::string& text) {
#ifndef _WIN32
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const fs::path partial = fs::path(file) += ".tmp";
    const int out = ::open(partial.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (out < 0) {
        return false;
    }
    bool ok = ::write(out, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    ok = ::fsync(out) == 0 && ok;
    if (::close(out) != 0 || !ok) {
        return false;
    }
    fs::rename(partial, file, ec);
    return !ec;
#else
    (void)file;
    (void)text;
    return false;
#endif
}

} // namespace

std::string decodeText(const std::string& escaped) {
    std::string out;
    for (size_t i = 0; i < escaped.size(); ++i) {
        if (escaped[i] != '\\' || i + 1 >= escaped.size()) {
            out += escaped[i];
            continue;
        }
        const char next = escaped[++i];
        if (next == 'x' && i + 2 < escaped.size()) {
            out += static_cast<char>(std::strtol(escaped.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += next == 'n' ? '\n' : next == 't' ? '\t' : next == 'r' ? '\r' : next == 'e' ? '\x1b' : next;
        }
    }
    return out;
}

std::vector<Network> parseScan(const std::string& output) {
    std::vector<Network> found;
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        // adresse, fréquence, signal, drapeaux, nom : séparés par des tabulations
        std::vector<std::string> fields;
        std::istringstream parts(line);
        std::string part;
        while (std::getline(parts, part, '\t')) {
            fields.push_back(part);
        }
        if (fields.size() < 5) {
            continue;
        }
        Network network;
        network.ssid = decodeText(fields[4]);
        if (network.ssid.empty() || network.ssid.find_first_not_of('\0') == std::string::npos) {
            continue;
        }
        network.signal = std::atoi(fields[2].c_str());
        const auto has = [&](const char* word) { return fields[3].find(word) != std::string::npos; };
        network.security = has("EAP") && !has("PSK") && !has("SAE") ? Security::Unsupported
                           : has("PSK")                            ? Security::Wpa2
                           : has("SAE")                            ? Security::Wpa3
                           : has("WEP")                            ? Security::Unsupported
                                                                   : Security::Open;
        const auto same = std::find_if(found.begin(), found.end(),
                                       [&](const Network& n) { return n.ssid == network.ssid; });
        if (same == found.end()) {
            found.push_back(network);
        } else if (network.signal > same->signal) {
            *same = network;
        }
    }
    std::stable_sort(found.begin(), found.end(),
                     [](const Network& a, const Network& b) { return a.signal > b.signal; });
    return found;
}

Status parseStatus(const std::string& output) {
    Status status;
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        if (line == "wpa_state=COMPLETED") {
            status.connected = true;
        } else if (line.rfind("ssid=", 0) == 0) {
            status.ssid = decodeText(line.substr(5));
        }
    }
    return status;
}

std::string addNetwork(const std::string& conf, const Network& network, const std::string& key) {
    const std::string name = "    ssid=" + hexadecimal(network.ssid);
    std::istringstream lines(conf);
    std::string line, block, kept;
    bool inside = false, same = false;
    int priority = 0;
    while (std::getline(lines, line)) {
        if (line == "network={") {
            inside = true;
            same = false;
            block.clear();
        }
        if (!inside) {
            continue;
        }
        block += line + '\n';
        same = same || line == name;
        if (line.rfind("    priority=", 0) == 0) {
            priority = std::max(priority, std::atoi(line.c_str() + 13));
        }
        if (line == "}") {
            inside = false;
            if (!same) {
                kept += block;
            }
        }
    }
    block = "network={\n" + name + "\n";
    // La clé va jusqu'au dernier guillemet de la ligne : les siens n'ont pas à être échappés
    if (network.security == Security::Open) {
        block += "    key_mgmt=NONE\n";
    } else if (network.security == Security::Wpa3) {
        block += "    key_mgmt=SAE\n    ieee80211w=2\n    psk=\"" + key + "\"\n";
    } else {
        block += "    key_mgmt=WPA-PSK\n    psk=\"" + key + "\"\n";
    }
    block += "    priority=" + std::to_string(priority + 1) + "\n}\n";
    return kept + block;
}

bool wired(const fs::path& interfaces) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(interfaces, ec)) {
        std::error_code missing;
        // Carte matérielle filaire : ni boucle locale, ni interface virtuelle, ni Wi-Fi
        if (!fs::exists(entry.path() / "device", missing) || fs::exists(entry.path() / "wireless", missing) ||
            fs::exists(entry.path() / "phy80211", missing)) {
            continue;
        }
        std::ifstream type(entry.path() / "type"), carrier(entry.path() / "carrier");
        int kind = 0, link = 0;
        if (type >> kind && kind == 1 && carrier >> link && link == 1) {
            return true;
        }
    }
    return false;
}

bool available() {
    std::error_code ec;
    return fs::exists(setting("CDPLAT_IN3D_WPA_SOCKET", "/run/wpa_supplicant/wlan0"), ec) &&
           !wired(setting("CDPLAT_IN3D_NET", "/sys/class/net"));
}

void startScan() { cli("scan"); }

std::vector<Network> scanResults() { return parseScan(cli("scan_results")); }

Status status() { return parseStatus(cli("status")); }

int signalBars(int signal) { return signal >= -55 ? 3 : signal >= -67 ? 2 : 1; }

int linkLevel() {
    std::error_code ec;
    if (!fs::exists(setting("CDPLAT_IN3D_WPA_SOCKET", "/run/wpa_supplicant/wlan0"), ec)) {
        return -1;
    }
    if (!status().connected) {
        return 0;
    }
    const std::string poll = cli("signal_poll");
    const size_t at = poll.find("RSSI=");
    return at == std::string::npos ? 1 : signalBars(std::atoi(poll.c_str() + at + 5));
}

fs::path confFile() { return settingsDir() / "wifi.conf"; }

bool connect(const Network& network, const std::string& key, std::string& previous) {
    std::ifstream in(confFile(), std::ios::binary);
    previous.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (!write(confFile(), addNetwork(previous, network, key))) {
        return false;
    }
    apply();
    return true;
}

void restore(const std::string& previous) {
    write(confFile(), previous);
    apply();
}

} // namespace cdp::wifi
