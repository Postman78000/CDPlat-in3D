// Bibliothèque commune du choix de la sortie Bluetooth : déroulement de la liste avec un moteur
// factice (recherche, liste terminée par « Annuler », garde, choix, connexion, annulation,
// délai, absence de Bluetooth), puis la même liste ouverte depuis le contrôleur du lecteur USB.
#include "test_check.h"

#include "plugins/common/bluetooth/bluetooth_picker.h"

#include <string>
#include <vector>

namespace {

using namespace std::chrono_literals;

class FakeEngine : public IPlayerEngine {
public:
    void executeCommand(char cmd) override { commands += cmd; }
    void selectBluetoothDevice(int index) override { selected = index; }
    bool isCDInitialized() const override { return false; }
    bool isPlaying() const override { return false; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 0; }
    void setEventCallback(std::function<void(const PlayerEvent&)>) override {}
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    unsigned capabilities() const override { return withBluetooth ? CAP_BLUETOOTH : 0u; }

    std::string commands;
    int selected{-1};
    bool withBluetooth{true};
};

PlayerEvent listOf(std::vector<BluetoothDeviceInfo> devices) {
    PlayerEvent event{PlayerEvent::BLUETOOTH_DEVICE_LIST, 0, true, ""};
    event.bluetoothDevices = std::move(devices);
    return event;
}

void testFlow() {
    cdpbt::Hub& hub = cdpbt::Hub::instance();
    hub.reset();
    cdpbt::BluetoothPicker picker;
    cdpbt::TimePoint now{};

    // Sans moteur : rien à proposer
    CHECK(!picker.available() && !picker.open(now) && !picker.visible());

    FakeEngine engine;
    hub.bind(&engine);
    CHECK(picker.available());
    CHECK(picker.open(now));
    CHECK(engine.commands == "O" && picker.view().visible && picker.view().loading);

    // La liste du moteur, terminée par « Annuler » ; la sortie préférée est sélectionnée
    hub.setPreferredOutput([] { return std::string("AA:02"); });
    hub.publish(listOf({{"Enceinte", "AA:01", true, false}, {"Casque", "AA:02", true, false}}));
    picker.tick(now);
    CHECK(!picker.view().loading && picker.view().names.size() == 3);
    CHECK(picker.view().names[0] == "Enceinte" && picker.view().names[2] == "Annuler");
    CHECK(picker.view().selected == 1);

    // Juste après l'apparition : le contact est ignoré ; ensuite, il choisit
    picker.choose(1, now + 100ms);
    CHECK(engine.selected == -1 && !picker.view().loading);
    picker.move(-5);
    CHECK(picker.view().selected == 0);
    picker.move(9);
    CHECK(picker.view().selected == 2);
    picker.choose(1, now + 400ms);
    CHECK(engine.selected == 1 && picker.view().loading);

    // Connexion obtenue : la liste se ferme et le témoin s'allume
    hub.publish(PlayerEvent{PlayerEvent::BLUETOOTH_CONNECTED, 1, true, "AA:02"});
    picker.tick(now + 500ms);
    CHECK(!picker.visible() && picker.view().connected && hub.connected());

    // « Annuler » : le moteur abandonne la sélection
    engine.commands.clear();
    now += 1s;
    CHECK(picker.open(now));
    hub.publish(listOf({{"Enceinte", "AA:01", true, false}}));
    picker.tick(now);
    picker.choose(1, now + 400ms);
    CHECK(!picker.visible() && engine.commands == "OX" && engine.selected == 1);

    // Échec de connexion : la liste se ferme et l'échec est signalé une fois
    now += 2s;
    CHECK(picker.open(now));
    PlayerEvent failure{PlayerEvent::PLAYER_ERROR, 0, false, "Echec connexion Bluetooth"};
    failure.errorDomain = 1;
    hub.publish(failure);
    picker.tick(now);
    CHECK(!picker.visible() && picker.takeFailure() && !picker.takeFailure());

    // Sans réponse du moteur : la recherche est abandonnée après 30 s
    now += 1s;
    CHECK(picker.open(now));
    picker.tick(now + 29s);
    CHECK(picker.visible());
    picker.tick(now + 31s);
    CHECK(!picker.visible());

    // Moteur compilé sans Bluetooth
    engine.withBluetooth = false;
    CHECK(!picker.available() && !picker.open(now));

    hub.reset();
}

} // namespace

int main() {
    testFlow();
    return TEST_RESULT();
}
