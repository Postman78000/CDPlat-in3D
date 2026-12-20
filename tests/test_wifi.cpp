// Wi-Fi : lecture des sorties de wpa_cli et écriture de wifi.conf. Aucun réseau réel
#include "core/wifi.h"
#include "test_check.h"

#include <filesystem>
#include <fstream>

using namespace cdp::wifi;

namespace {

void testParse() {
    const auto networks = parseScan(
        "bssid / frequency / signal level / flags / ssid\n"
        "aa:aa\t2412\t-70\t[WPA2-PSK-CCMP][ESS]\tMaison\n"
        "bb:bb\t5180\t-40\t[WPA2-PSK-CCMP][ESS]\tMaison\n"
        "cc:cc\t2412\t-55\t[ESS]\tCaf\\xc3\\xa9\n"
        "dd:dd\t2412\t-60\t[WPA2-EAP-CCMP][ESS]\tBureau\n"
        "ee:ee\t2412\t-80\t[WPA2-SAE-CCMP][ESS]\tNeuf\n"
        "ff:ff\t2412\t-50\t[WPA2-PSK-CCMP][ESS]\t\\x00\\x00\n");
    CHECK(networks.size() == 4);
    CHECK(networks[0].ssid == "Maison" && networks[0].signal == -40);
    CHECK(networks[1].ssid == "Caf\xc3\xa9" && networks[1].security == Security::Open);
    CHECK(networks[2].security == Security::Unsupported);
    CHECK(networks[3].security == Security::Wpa3);
    const Status status = parseStatus("bssid=aa\nssid=Maison\nwpa_state=COMPLETED\n");
    CHECK(status.connected && status.ssid == "Maison");
    CHECK(!parseStatus("wpa_state=SCANNING\n").connected);
}

void testConf() {
    const std::string first = addNetwork("", {"A\"b", -50, Security::Wpa2}, "se\"cret #1");
    CHECK(first == "network={\n    ssid=412262\n    key_mgmt=WPA-PSK\n    psk=\"se\"cret #1\"\n    priority=1\n}\n");
    const std::string second = addNetwork(first, {"C", -50, Security::Open}, "");
    CHECK(second.find("priority=2") != std::string::npos && second.find("412262") != std::string::npos);
    // Même nom : remplacé, et de nouveau devant
    const std::string third = addNetwork(second, {"A\"b", -50, Security::Wpa2}, "autre-cle");
    CHECK(third.find("cret") == std::string::npos && third.find("priority=3") != std::string::npos);
    CHECK(third.find("ssid=43") != std::string::npos);
}

void testWired() {
    namespace fs = std::filesystem;
    const fs::path net = fs::temp_directory_path() / "cdp_test_wifi_net";
    fs::remove_all(net);
    const auto add = [&](const char* name, const char* carrier, bool device, bool wireless) {
        fs::create_directories(net / name);
        std::ofstream(net / name / "type") << "1\n";
        std::ofstream(net / name / "carrier") << carrier << '\n';
        if (device) fs::create_directories(net / name / "device");
        if (wireless) fs::create_directories(net / name / "wireless");
    };
    add("wlan0", "1", true, true);
    add("veth0", "1", false, false);
    add("eth0", "0", true, false);
    CHECK(!wired(net));                 // câble débranché
    add("eth0", "1", true, false);
    CHECK(wired(net));
    fs::remove_all(net);
}

} // namespace

int main() {
    CHECK(signalBars(-40) == 3 && signalBars(-60) == 2 && signalBars(-80) == 1);
    testWired();
    testParse();
    testConf();
    return TEST_RESULT();
}
