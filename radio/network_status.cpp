#include "plugins/common/ui_pack/messages.h"
#include "network_status.h"

#include "files.h"
#include "text.h"
#include "core/platform.h"
#if CDP_OS_ANDROID
#include "core/android_bridge.h"
#endif

#if CDP_OS_WINDOWS
  #include <winsock2.h>
  #include <ws2tcpip.h>
  #include <windows.h>
  #include <iphlpapi.h>
  #include <wlanapi.h>
  #include <vector>
#else
  #include <filesystem>
#endif

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>

namespace webradio {

std::string linkName(LinkType type) {
    switch (type) {
        case LinkType::Wifi: return cdpack::text("tuner.afficheur.reseau.wifi");
        case LinkType::Ethernet: return cdpack::text("tuner.afficheur.reseau.ethernet");
        default: return cdpack::text("tuner.afficheur.hors_ligne");
    }
}

int networkBars(const NetworkInfo& info, double quality) {
    if (!info.online()) {
        return 0;
    }
    if (info.type == LinkType::Ethernet) {
        return 4;
    }
    if (info.wifiPercent >= 0) {
        // Par quarts : 1 à 25 % donne une barre
        return std::clamp((info.wifiPercent + 24) / 25, 0, 4);
    }
    return std::clamp(static_cast<int>(std::lround(4 * quality)), 0, 4);
}

double receptionQuality(bool playing, double bufferS, double rateRatio, int underruns) {
    if (!playing) {
        return 0;
    }
    return 0.5 * std::clamp(bufferS / 2.0, 0.0, 1.0) + 0.3 * std::clamp(rateRatio, 0.0, 1.0) +
           0.2 * (1.0 - std::clamp(underruns / 3.0, 0.0, 1.0));
}

int parseProcWireless(const std::string& content, std::string& interfaceName) {
    std::istringstream lines(content);
    std::string line;
    while (std::getline(lines, line)) {
        // « wlan0: 0000   54.  -56.  -256  ... » ; qualité sur 70
        const size_t colon = line.find(':');
        if (colon == std::string::npos) {
            continue;
        }
        std::istringstream fields(line.substr(colon + 1));
        std::string status;
        double link = -1;
        if (fields >> status >> link && link >= 0) {
            interfaceName = trim(line.substr(0, colon));
            return std::clamp(static_cast<int>(std::lround(link * 100 / 70)), 0, 100);
        }
    }
    return -1;
}

#if CDP_OS_WINDOWS

namespace {

int wlanQuality() {
    // wlanapi.dll manque sur certains Windows : chargée à la demande
    if (!LoadLibraryExW(L"wlanapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        return -1;
    }
    DWORD version = 0;
    HANDLE handle = nullptr;
    if (WlanOpenHandle(2, nullptr, &version, &handle) != ERROR_SUCCESS) {
        return -1;
    }
    int quality = -1;
    WLAN_INTERFACE_INFO_LIST* interfaces = nullptr;
    if (WlanEnumInterfaces(handle, nullptr, &interfaces) == ERROR_SUCCESS) {
        for (DWORD i = 0; i < interfaces->dwNumberOfItems && quality < 0; ++i) {
            const WLAN_INTERFACE_INFO& item = interfaces->InterfaceInfo[i];
            if (item.isState != wlan_interface_state_connected) {
                continue;
            }
            DWORD size = 0;
            void* data = nullptr;
            if (WlanQueryInterface(handle, &item.InterfaceGuid,
                                   wlan_intf_opcode_current_connection, nullptr, &size, &data,
                                   nullptr) == ERROR_SUCCESS) {
                quality = static_cast<int>(static_cast<WLAN_CONNECTION_ATTRIBUTES*>(data)
                                               ->wlanAssociationAttributes.wlanSignalQuality);
                WlanFreeMemory(data);
            }
        }
        WlanFreeMemory(interfaces);
    }
    WlanCloseHandle(handle, nullptr);
    return quality;
}

} // namespace

NetworkInfo queryNetwork() {
    NetworkInfo info;
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buffer;
    ULONG result = ERROR_BUFFER_OVERFLOW;
    for (int attempt = 0; attempt < 3 && result == ERROR_BUFFER_OVERFLOW; ++attempt) {
        buffer.resize(size);
        result = GetAdaptersAddresses(
            AF_UNSPEC,
            GAA_FLAG_INCLUDE_GATEWAYS | GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                GAA_FLAG_SKIP_DNS_SERVER,
            nullptr, reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()), &size);
    }
    if (result != NO_ERROR) {
        return info;
    }
    // Une liaison active possède une passerelle : les adaptateurs virtuels
    // inactifs sont ainsi écartés
    for (auto* adapter = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()); adapter;
         adapter = adapter->Next) {
        if (adapter->OperStatus != IfOperStatusUp || !adapter->FirstGatewayAddress) {
            continue;
        }
        if (adapter->IfType == IF_TYPE_IEEE80211) {
            info.type = LinkType::Wifi;
            info.wifiPercent = wlanQuality();
            return info;
        }
        if (adapter->IfType != IF_TYPE_SOFTWARE_LOOPBACK) {
            info.type = LinkType::Ethernet;
        }
    }
    return info;
}

#elif CDP_OS_ANDROID

// /proc/net/wireless et /sys/class/net sont interdits aux applications : l'état vient de
// ConnectivityManager (EF-AND-48)
NetworkInfo queryNetwork() {
    NetworkInfo info;
    switch (cdp::android::networkType()) {
    case 1:
        info.type = LinkType::Wifi;
        info.wifiPercent = cdp::android::wifiPercent();
        break;
    case 2:
        info.type = LinkType::Ethernet;
        break;
    default:
        break;
    }
    return info;
}

#else

NetworkInfo queryNetwork() {
    namespace fs = std::filesystem;
    NetworkInfo info;
    std::error_code code;
    const auto up = [](const fs::path& interfaceDir) {
        std::string state;
        return readFile(interfaceDir / "operstate", state) && trim(state) == "up";
    };
    std::string content, wireless;
    if (readFile("/proc/net/wireless", content)) {
        const int percent = parseProcWireless(content, wireless);
        if (percent >= 0 && up(fs::path("/sys/class/net") / wireless)) {
            info.type = LinkType::Wifi;
            info.wifiPercent = percent;
            return info;
        }
    }
    for (fs::directory_iterator it("/sys/class/net", code), end; !code && it != end;
         it.increment(code)) {
        const std::string name = it->path().filename().string();
        if (name == "lo" || !up(it->path())) {
            continue;
        }
        if (fs::exists(it->path() / "wireless", code)) {
            info.type = LinkType::Wifi;
            return info;
        }
        info.type = LinkType::Ethernet;
    }
    return info;
}

#endif

} // namespace webradio
