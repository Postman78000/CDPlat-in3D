// Tuner 2D de bout en bout, avec un moteur factice (aucun réseau) : contacts sur l'image -> commandes
// du moteur, texte de l'afficheur et changement d'état de la façade composée (issue #34).
// Exigences couvertes : #34 (tuner en 2D)
#include "test_check.h"

#include "radio_appliance2d.h"
#include "radio_mock_backend.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace fb2d;
using webradio::RadioEvent;
using webradio::StreamState;

namespace {

// Centre d'une commande d'après la mise en page exportée (le rectangle d'image d'une touche peut être
// plus large que la touche : il couvre tout ce qui change quand elle change)
void centerOf(const RadioAppliance2d& app, const char* name, float& x, float& y) {
    for (const nlohmann::json& e : app.assets().description()["zones"]["elements_de_la_mise_en_page"]) {
        if (e.value("commande", "") == name) {
            const IRect r = rectFrom(e["rect"]);
            x = static_cast<float>(r.x + r.w / 2);
            y = static_cast<float>(r.y + r.h / 2);
            return;
        }
    }
    const IRect r = app.view().buttonRect(name);
    x = static_cast<float>(r.x + r.w / 2);
    y = static_cast<float>(r.y + r.h / 2);
}

void click(RadioAppliance2d& app, const char* name) {
    float x = 0, y = 0;
    centerOf(app, name, x, y);
    app.pointerDown(x, y);
    app.pointerUp(x, y);
}

int pixelsDiffering(const Image& a, const Image& b) {
    int n = 0;
    for (size_t i = 0; i + 3 < a.rgba.size() && i + 3 < b.rgba.size(); i += 4) {
        n += (a.rgba[i] != b.rgba[i] || a.rgba[i + 1] != b.rgba[i + 1] || a.rgba[i + 2] != b.rgba[i + 2]) ? 1 : 0;
    }
    return n;
}

// Une façade : toutes ses touches tiennent dans l'image ; marche, lecture, texte, spectre
bool run(const std::string& folder, int facade, const char* dumpPath) {
    MockRadioBackend backend;
    webradio::RadioSetup setup;
    setup.choices.facade = facade;
    RadioAppliance2d app(setup, [] {});
    std::string error;
    if (!app.load(folder, error)) {
        std::printf("images exportées absentes (%s) : essai ignoré\n", error.c_str());
        return false;
    }
    app.useBackend(backend);
    std::string switched;
    app.connect([&](const std::string& target) { switched = target; });

    Canvas canvas;
    canvas.resize(app.width(), app.height());
    double now = 0;
    const auto step = [&] {
        now += 20;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        app.update(now);
        return app.render(canvas, now);
    };

    // Éteint : façade au repos, puis plus rien à redessiner
    CHECK(step() == canvas.bounds());
    CHECK(!app.isOn());
    CHECK(step().empty());
    const Image rest = canvas.image();
    for (const char* name : {"power", "play", "stop", "next", "previous", "preset1", "preset8", "country", "cd"}) {
        const IRect r = app.view().buttonRect(name);
        CHECK(!r.empty());
        CHECK(r.x >= 0 && r.y >= 0 && r.x + r.w <= canvas.width() && r.y + r.h <= canvas.height());
        float x = 0, y = 0;
        centerOf(app, name, x, y);
        CHECK(app.commandAt(x, y) == name);
    }

    // Marche : le tuner s'allume, la façade est redessinée
    click(app, "power");
    for (int i = 0; i < 10 && !app.isOn(); ++i) {
        step();
    }
    CHECK(app.isOn());
    backend.pending.push_back({});
    backend.pending.back().type = RadioEvent::Type::BandLoaded;
    backend.pending.back().band = mockBand("FR", 40);
    for (int i = 0; i < 5; ++i) {
        step();
    }
    CHECK(pixelsDiffering(rest, canvas.image()) > 0);
    const Image idle = canvas.image();

    // Lecture : texte de l'afficheur et spectre
    backend.state(StreamState::Live);
    backend.title("ARTISTE - TITRE");
    backend.levels.assign(16, 3);
    backend.vu = {-6.0, -9.0};
    IRect seen;
    for (int i = 0; i < 20; ++i) {
        seen = seen.unite(step());
    }
    CHECK(!seen.empty());
    CHECK(app.state().power);
    CHECK(app.needsFrame());
    CHECK(pixelsDiffering(idle, canvas.image()) > 0);

    // Touche CD : demande de bascule
    click(app, "cd");
    for (int i = 0; i < 5; ++i) {
        step();
    }
    CHECK(switched == "cd");

    // Arrêt par la touche marche
    click(app, "power");
    for (int i = 0; i < 10 && app.isOn(); ++i) {
        step();
    }
    CHECK(!app.isOn());
    if (dumpPath) {
        // Pour regarder le résultat : FB2D_DUMP_RADIO=<dossier>
        click(app, "power");
        for (int i = 0; i < 10 && !app.isOn(); ++i) {
            step();
        }
        for (int i = 0; i < 20; ++i) {
            step();
        }
        const std::string file = std::string(dumpPath) + "/tuner_f" + std::to_string(facade) + ".png";
        stbi_write_png(file.c_str(), canvas.width(), canvas.height(), 4, canvas.image().rgba.data(),
                       canvas.width() * 4);
    }
    app.disconnect();
    return true;
}

} // namespace

int main() {
    const char* dump = std::getenv("FB2D_DUMP_RADIO");
    int ran = 0;
    for (int facade = 1; facade <= 3; ++facade) {
        const std::string folder = std::string(CDP_TEST_ROOT) + "/tuner_f" + std::to_string(facade) +
                                   "/champagne/paysage_16x9/petit";
        ran += run(folder, facade, dump) ? 1 : 0;
    }
    if (ran == 0) {
        return 77;
    }
    return TEST_RESULT();
}
