// Page 2D du tuner : description des trois façades, gestes transmis à la même
// logique qu'en 3D, état envoyé et angles des instruments.
//   test_radio_web [--export dossier] : écrit aussi une page d'essai par façade
#include "test_check.h"
#include "radio_scenario.h"

#include "../plugins/radio_web/radio_web_model.h"
#include "radio/surface/radio_popup.h"
#include "radio/surface/vu_scale.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

using radio2d::RadioWebModel;
using nlohmann::json;

namespace {

radio3d::FacadeLayout facade(int number) {
    radio3d::FacadeLayout layout;
    std::string error;
    CHECK(radio3d::parseFacadeLayout(radio3d::builtInLayoutJson(), number, layout, error));
    return layout;
}

// Geste complet au centre d'un élément, traité par le modèle puis la logique
void tap(RadioWebModel& model, RadioScenario& scenario, float x, float y) {
    model.pointer("down", x, y);
    model.process(scenario.ui->view(), *scenario.ui);
    scenario.step(40);
    model.pointer("up", x, y);
    model.process(scenario.ui->view(), *scenario.ui);
    scenario.step(400);
}

void testFacade(int number) {
    const radio3d::FacadeLayout layout = facade(number);
    RadioWebModel model(layout, "noir");
    const json description = json::parse(model.layoutJson(), nullptr, false);
    CHECK(description.is_object() && description["facade"] == number);
    CHECK(description["texture"] == "assets/textures/metal_brosse_noir_2048.png");
    CHECK(description["elements"].size() == layout.elements.size());
    CHECK(description["vu"]["marks"].size() == 7);
    CHECK(description["popup"]["countryLines"].size() == 9);

    // Mêmes commandes sur les trois façades
    RadioScenario scenario(number);
    scenario.play(number);
    const auto centre = [&](const char* id) {
        const radio3d::Element* e = layout.find(id);
        return std::pair<float, float>(e->rect.cx(), e->rect.cy());
    };
    scenario.backend.calls.clear();
    for (const char* id : {"stop", "play", "mute", "mute", "next"}) {
        tap(model, scenario, centre(id).first, centre(id).second);
    }
    scenario.step(800);
    const std::vector<std::string> calls = scenario.backend.commands();
    CHECK(calls.size() >= 5);
    CHECK(calls[0] == "stop" && calls[1].rfind("play ", 0) == 0);
    CHECK(calls[2] == "muet" && calls[3] == "son" && calls.back().rfind("play ", 0) == 0);

    // Molette hors des boutons : volume ; touches du clavier
    model.wheel(5, 300, -1);
    model.key("-", false, false);
    model.key("-", false, false);
    model.process(scenario.ui->view(), *scenario.ui);
    scenario.step(20);
    CHECK(scenario.ui->view().volume == 40);

    // Rotation au doigt du bouton VOLUME, dans le plan de l'écran
    const radio3d::Element* volume = layout.find("volume");
    const auto finger = [&](float degrees) {
        const float radians = degrees * 3.14159265f / 180;
        return std::pair<float, float>(
            volume->rect.cx() + std::sin(radians) * volume->radius * 0.7f,
            volume->rect.cy() - std::cos(radians) * volume->radius * 0.7f);
    };
    model.pointer("down", finger(0).first, finger(0).second);
    for (float a = 5; a <= 135.1f; a += 5) {
        model.pointer("move", finger(a).first, finger(a).second);
    }
    model.pointer("up", finger(135).first, finger(135).second);
    model.process(scenario.ui->view(), *scenario.ui);
    scenario.step(20);
    CHECK(std::abs(scenario.ui->view().volume - 90) <= 1);

    // État envoyé : les angles des instruments sont ceux du modèle de vue
    const webradio::RadioView view = scenario.ui->view();
    const json state = model.state(view);
    CHECK(std::abs(state["vuAngles"][0].get<double>() - radio3d::vuAngle(view.vuLeftDb)) < 1e-4);
    CHECK(std::abs(state["vuAngles"][1].get<double>() - radio3d::vuAngle(view.vuRightDb)) < 1e-4);
    CHECK(state["dialPosition"].get<double>() == view.dialPosition);
    CHECK(std::abs(state["knobs"]["volume"].get<double>() - (-135 + 2.7 * view.volume)) < 1e-6);
    CHECK(state["lcd"].contains("name") && state["presetLegends"].size() == 8);

    // Popup des pays : ouverture, choix d'un clic dans la liste
    tap(model, scenario, centre("country").first, centre("country").second);
    scenario.backend.event(webradio::RadioEvent::Type::CountriesLoaded);
    scenario.backend.pending.back().countries = {{"FR", "", 10}, {"BE", "", 5}, {"US", "", 3}};
    scenario.backend.pending.back().source = webradio::Source::Network;
    scenario.step(20);
    CHECK(model.state(scenario.ui->view())["countryLines"].size() == 4);
    const radio3d::Rect line = radio3d::countryLine(3);
    tap(model, scenario, line.cx(), line.cy());
    CHECK(!scenario.ui->view().countries.visible && scenario.ui->view().country == "BE");
}

// Page d'essai autonome : la page réelle alimentée par un état figé
void exportPage(const std::filesystem::path& directory, int number, const char* finish) {
    RadioWebModel model(facade(number), finish);
    RadioScenario scenario(number);
    scenario.play(number);
    std::ofstream out(directory / ("essai" + std::to_string(number) + ".js"), std::ios::binary);
    out << "window.cdp_radio_getLayout = async () => (" << model.layoutJson() << ");\n"
        << "window.cdp_ready = async () => { window.cdp.onState("
        << model.state(scenario.ui->view()).dump() << "); };\n"
        << "window.cdp_radio_pointer = window.cdp_radio_wheel = window.cdp_key = () => {};\n";
    std::ofstream page(directory / ("essai" + std::to_string(number) + ".html"),
                       std::ios::binary);
    page << "<!doctype html><html lang=\"fr\"><head><meta charset=\"utf-8\">"
         << "<link rel=\"stylesheet\" href=\"radio.css\"></head><body><div id=\"stage\"></div>"
         << "<script src=\"font5x7.js\"></script><script src=\"essai" << number
         << ".js\"></script><script src=\"radio.js\"></script></body></html>";
}

} // namespace

int main(int argc, char* argv[]) {
    for (int number = 1; number <= 3; ++number) {
        testFacade(number);
    }
    if (argc > 2 && std::string(argv[1]) == "--export") {
        const std::filesystem::path directory = argv[2];
        exportPage(directory, 1, "champagne");
        exportPage(directory, 2, "noir");
        exportPage(directory, 3, "argent");
    }
    return TEST_RESULT();
}
