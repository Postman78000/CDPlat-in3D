// Contrat des styles : adaptateurs du tuner et du lecteur USB, catalogue des champs et des commandes
#include "../style/adaptateurs/radio_adapter.h"
#include "../style/adaptateurs/usb_adapter.h"
#include "test_check.h"

using namespace cdpstyle;

namespace {

// Tout ce qu'un adaptateur produit est au catalogue, avec le bon type
void checkCatalog(const ScreenState& state) {
    for (const auto& [name, value] : state.fields) {
        const FieldSpec* spec = findField(name);
        CHECK(spec != nullptr);
        if (spec) {
            CHECK(value.index() == static_cast<size_t>(spec->type));
        }
    }
    for (const auto& command : state.commands) {
        CHECK(isKnownCommand(command.first));
    }
}

void testCommon() {
    CHECK(formatClock(245) == "4:05" && formatClock(0) == "0:00" && formatClock(-1).empty());
    ScreenState s;
    s.set("titre", "");
    CHECK(!s.has("titre"));
    s.set("volume", 12);
    CHECK(s.number("volume") == 12 && s.text("volume").empty());
}

void testRadio() {
    webradio::RadioView view;
    view.power = true;
    view.state = webradio::StreamState::Live;
    view.station = "Station A";
    view.title = "—";
    view.genre = "JAZZ";
    view.position = "P1";
    view.volume = 40;
    view.presets[0].filled = true;
    view.presets[0].active = true;
    view.presets[0].name = "Station A";
    view.buttons["play"] = {false, true, true};

    const ScreenState s = radioState(view);
    checkCatalog(s);
    CHECK(s.text("principal") == "Station A" && s.text("genre") == "JAZZ" && s.flag("direct"));
    CHECK(!s.has("titre"));                              // « — » : champ absent
    CHECK(s.memories.size() == 8 && s.memories[0].current && !s.memories[1].filled);
    CHECK(s.command("lecture").available);
    CHECK(s.window.kind == WindowKind::None);

    auto inputs = radioInputs({"memoire", Phase::Press, 3}, s);
    CHECK(inputs.size() == 1 && inputs[0].text == "preset3" &&
          inputs[0].type == webradio::RadioInput::Type::PointerDown);
    CHECK(radioInputs({"memoire", Phase::Tap, 9}, s).empty());
    inputs = radioInputs({"volume", Phase::Tap, 55}, s);
    CHECK(inputs.size() == 1 && inputs[0].index == 15);
    CHECK(radioInputs({"source.usb"}, s).size() == 2);
    CHECK(radioInputs({"ejecter"}, s).empty());
    CHECK(radioInputs({"fenetre.fermer"}, s).empty());   // aucune fenêtre ouverte

    view.countries.visible = true;
    view.countries.items = {{"FR", "France", 12, false}};
    const ScreenState open = radioState(view);
    CHECK(open.window.kind == WindowKind::List && open.window.items.size() == 1);
    inputs = radioInputs({"fenetre.choisir", Phase::Tap, 0}, open);
    CHECK(inputs.size() == 1 && inputs[0].type == webradio::RadioInput::Type::ListSelect);

    view.power = false;
    CHECK(!radioState(view).has("principal"));
}

void testUsb() {
    using cdpusb::UsbInput;
    cdpusb::UsbView view;
    view.power = true;
    view.screen = cdpusb::Screen::Playing;
    view.artist = "Artiste";
    view.title = "Deux";
    view.number = 2;
    view.total = 3;
    view.position = 30;
    view.duration = 120;
    view.shuffle = 1;
    view.upcoming = {{1, "Un", 100, false}, {2, "Deux", 120, true}, {3, "Trois", 0, false}};
    auto cover = std::make_shared<cdpusb::CoverImage>();
    cover->width = cover->height = 1;
    cover->rgba = {1, 2, 3, 4};
    view.cover = cover;

    ScreenState s = usbState(view);
    checkCatalog(s);
    CHECK(s.text("etat") == "lecture" && s.text("reste") == "-1:30" && s.number("progression") == 0.25);
    CHECK(s.list.size() == 2 && s.list[0].current && s.list[1].detail.empty());
    CHECK(s.text("suivant") == "Trois");
    CHECK(s.cover.rgba && s.cover.rgba->size() == 4 && s.cover.width == 1);

    auto inputs = usbInputs({"volume.pas", Phase::Tap, 2}, s);
    CHECK(inputs.size() == 1 && inputs[0].index == -2 && inputs[0].text == "slider");
    inputs = usbInputs({"source.radio"}, s);
    CHECK(inputs.size() == 2 && inputs[1].text == "switch:radio");

    view.screen = cdpusb::Screen::SourceSelect;
    view.sources = {{"Clé A"}, {"Clé B"}, {"Clé C"}};
    view.sourceSelected = 0;
    s = usbState(view);
    checkCatalog(s);
    CHECK(s.window.kind == WindowKind::List && s.window.items.size() == 3);
    inputs = usbInputs({"fenetre.choisir", Phase::Tap, 2}, s);   // aller à la ligne, puis la valider
    CHECK(inputs.size() == 4 && inputs[1].index == 2 && inputs[3].index == 0 && inputs[3].text == "lcd");
    CHECK(usbInputs({"fenetre.choisir", Phase::Tap, 0}, s).size() == 2);
    CHECK(usbInputs({"fenetre.choisir", Phase::Tap, 7}, s).empty());

    view.power = false;
    CHECK(!usbState(view).has("principal"));
}

} // namespace

int main() {
    testCommon();
    testRadio();
    testUsb();
    return TEST_RESULT();
}
