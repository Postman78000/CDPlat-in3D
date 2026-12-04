// Page 2D du lecteur USB : description de la façade, état envoyé et gestes transmis aux
// mêmes contacts qu'en 3D, sans WebView.
//   test_usb_web [--export dossier] : écrit aussi layout.json et state.json
#include "test_check.h"

#include "usb_web_model.h"
#include "usb/surface/usb_lcd.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using cdpusb::Screen;
using cdpusb::UsbInput;
using cdpusb::UsbView;
using nlohmann::json;
using usb2d::UsbWebModel;
using Type = UsbInput::Type;

namespace {

usbsurf::FacadeLayout builtIn() {
    usbsurf::FacadeLayout layout;
    std::string error;
    CHECK(usbsurf::parseFacadeLayout(usbsurf::builtInLayoutJson(), layout, error));
    return layout;
}

UsbView playing() {
    UsbView v;
    v.power = true;
    v.hasKey = true;
    v.keyName = "Musique é";
    v.screen = Screen::Playing;
    v.number = 3;
    v.total = 12;
    v.position = 154;
    v.duration = 482;
    v.artist = "Miles Davis";
    v.title = "Freddie Freeloader";
    v.format = "FLAC 24/96";
    v.volume = 50;
    v.spectrum = {1, 4, 9, 2};
    for (const char* name : {"previous", "play", "next", "stop", "source", "power", "shuffle", "repeat",
                             "navigate", "switch:radio", "switch:cd", "mute"}) {
        v.buttons[name].enabled = true;
    }
    return v;
}

std::vector<UsbInput> run(UsbWebModel& model, const UsbView& view) {
    std::vector<UsbInput> out;
    model.process(view, [&out](const UsbInput& input) { out.push_back(input); });
    return out;
}

} // namespace

int main(int argc, char* argv[]) {
    const usbsurf::FacadeLayout layout = builtIn();
    UsbWebModel model(layout, "noir");

    // Description : tous les éléments, la texture de la finition, l'afficheur, le curseur
    const json description = json::parse(model.layoutJson(), nullptr, false);
    CHECK(description.is_object());
    CHECK(description["texture"] == "assets/textures/metal_brosse_noir_2048.png");
    CHECK(description["elements"].size() == layout.elements.size());
    CHECK(description["lcd"]["columns"] == 14 && description["lcd"]["rows"] == 12);
    CHECK(description["slider"]["present"] && description["slider"]["zone"][0] == 926);
    int keys = 0, modes = 0;
    for (const json& e : description["elements"]) {
        keys += e["kind"] == "key" ? 1 : 0;
        modes += e["kind"] == "modekey" ? 1 : 0;
    }
    CHECK(keys == 10 && modes == 3);

    // État : modèle de vue, contenu de l'afficheur et libellé du nom de la clé
    const UsbView view = playing();
    const json state = model.state(view);
    CHECK(state["power"] == true && state["volume"] == 50);
    CHECK(state["lcd"]["lit"] == true && !state["lcd"]["text"].get<std::string>().empty());
    CHECK(state["lcd"]["bottom"] == static_cast<int>(usbsurf::Bottom::Spectrum));
    CHECK(state["keyLabel"] == "CLE : Musique e");
    CHECK(state["buttons"]["play"]["enabled"] == true);
    UsbView off;
    CHECK(model.state(off)["keyLabel"] == "" && model.state(off)["lcd"]["lit"] == false);
    UsbView nokey = view;
    nokey.hasKey = false;
    CHECK(model.state(nokey)["keyLabel"] == "AUCUNE CLE");

    // Une touche : appui et relâchement sur la même touche
    const usbsurf::Element* next = layout.find("suivant");
    CHECK(next != nullptr);
    model.pointer("down", next->rect.cx(), next->rect.cy());
    std::vector<UsbInput> inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].type == Type::PointerDown && inputs[0].text == "next");
    model.pointer("up", next->rect.cx(), next->rect.cy());
    inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].type == Type::PointerUp && inputs[0].text == "next");
    // Relâché ailleurs : abandonné
    model.pointer("down", next->rect.cx(), next->rect.cy());
    run(model, view);
    model.pointer("up", 5, 5);
    inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].type == Type::PointerCancel);

    // Touches de bascule de la façade
    const usbsurf::Element* tuner = layout.find("bascule-tuner");
    model.pointer("down", tuner->rect.cx(), tuner->rect.cy());
    inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].text == "switch:radio");
    model.pointer("cancel", 0, 0);
    run(model, view);

    // Curseur : appui sur la rainure (10 au plus), poignée tenue, molette
    const usbsurf::SliderLayout& s = layout.slider;
    model.pointer("down", s.groove.cx(), s.groove.y);
    inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].type == Type::Volume && inputs[0].index == 60);
    CHECK(model.state(view)["sliderHeld"] == true);
    model.pointer("move", s.groove.cx(), s.groove.y + s.groove.h * 0.3f);
    inputs = run(model, view);
    CHECK(!inputs.empty() && inputs.back().type == Type::Volume);
    model.pointer("up", s.groove.cx(), s.groove.y);
    run(model, view);
    CHECK(model.state(view)["sliderHeld"] == false);
    model.wheel(s.zone.cx(), s.zone.cy(), 1);
    inputs = run(model, view);
    CHECK(inputs.size() == 1 && inputs[0].type == Type::Wheel && inputs[0].text == "slider");

    // En veille, seule la touche Marche répond
    const usbsurf::Element* play = layout.find("lecture");
    model.pointer("down", play->rect.cx(), play->rect.cy());
    CHECK(run(model, off).empty());
    model.pointer("cancel", 0, 0);
    run(model, off);

    if (argc >= 3 && std::string(argv[1]) == "--export") {
        const std::filesystem::path dir = argv[2];
        std::filesystem::create_directories(dir);
        std::ofstream(dir / "layout.json") << model.layoutJson();
        std::ofstream(dir / "state.json") << model.state(view).dump();
    }
    return TEST_RESULT();
}
