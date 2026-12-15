// Mode pile en 2D : trois appareils compacts superposés dans une image (issue #34). Un moteur factice
// pour le CD et pour le tuner (aucun réseau) ; contacts sur la pile -> l'appareil touché réagit, un seul
// appareil reste en marche, les pieds et les jeux ne répondent pas.
// Exigences couvertes : #34 (mode pile 16/9 et 16/10, cahier « Format compact et mode pile » §9)
#include "test_check.h"

#include "cd_appliance2d.h"
#include "definition_choice.h"
#include "pile_appliance2d.h"
#include "radio_appliance2d.h"
#include "radio_mock_backend.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <thread>

using namespace fb2d;

namespace {

class MockEngine : public IPlayerEngine {
public:
    std::string commands;
    int vol{100};
    bool muted{false};
    void enterStandby() override {}
    void executeCommand(char cmd) override { commands += cmd; }
    bool isCDInitialized() const override { return false; }
    bool isPlaying() const override { return false; }
    bool isPaused() const override { return false; }
    int getCurrentTrack() const override { return 0; }
    void setEventCallback(std::function<void(const PlayerEvent&)>) override {}
    SpectrumLCDAdapter* getSpectrumAdapter() override { return nullptr; }
    void setSpectrumAdapter(SpectrumLCDAdapter*) override {}
    void setVolume(int v) override { vol = v; }
    void setMuted(bool m) override { muted = m; }
    int volume() const override { return vol; }
    bool isMuted() const override { return muted; }
};

} // namespace

int main() {
    // Choix : qui voit la pile (paysage large à haute définition, 16/9 et 16/10), qui voit un appareil
    {
        Request r;
        const auto wants = [&](int w, int h, const char* orientation = "") {
            r.screenWidth = w;
            r.screenHeight = h;
            r.orientation = orientation;
            return wantsPile(r);
        };
        CHECK(wants(1920, 1080));
        CHECK(wants(1920, 1200));
        CHECK(wants(2560, 1440));
        CHECK(wants(1280, 800));
        CHECK(!wants(1024, 768));      // 4/3
        CHECK(!wants(1280, 768));      // 5/3
        CHECK(!wants(1024, 600));      // petit écran
        CHECK(!wants(1200, 1920));     // portrait
        CHECK(!wants(1920, 1080, "portrait"));
    }

    const std::string root = CDP_TEST_ROOT;
    MockEngine engine;
    MockRadioBackend backend;
    const std::vector<Variant> cdVariants = findVariants(root, "cd", "champagne");
    Request request;
    request.screenWidth = 1024;
    request.screenHeight = 600;
    std::string why;
    const Variant* chosen = choosePile(cdVariants, request, why);
    if (!chosen) {
        std::printf("images de la pile absentes : essai ignoré\n");
        return 77;
    }
    CHECK(chosen->compact && chosen->width == 1024 && chosen->height == 160);
    // Une pile de 1024 x 576 tient dans 1024 x 600 ; dans 1000 x 500 rien ne tient : la plus petite
    request.screenWidth = 1000;
    request.screenHeight = 500;
    CHECK(choosePile(cdVariants, request, why) == chosen);

    const auto folderOf = [&](const std::string& device) {
        for (const Variant& v : findVariants(root, device, "champagne")) {
            if (v.compact && v.definition == chosen->definition) {
                return v.folder;
            }
        }
        return std::filesystem::path();
    };

    std::string error;
    AssetSet usbFace;
    CHECK(usbFace.load(folderOf("usb"), error));
    webradio::RadioSetup setup;
    setup.choices.facade = 1;
    auto tuner = std::make_unique<RadioAppliance2d>(setup, [] {});
    CHECK(tuner->load(folderOf("tuner_f1"), error));
    tuner->useBackend(backend);
    auto player = std::make_unique<CdAppliance2d>(engine, [] {});
    CHECK(player->load(folderOf("cd"), error));

    PileAppliance2d pile(chosen->width);
    pile.add(std::make_unique<StillAppliance2d>("usb", usbFace.width(), usbFace.height(),
                                                usbFace.image(usbFace.description().value("fond", "fond.png"))));
    pile.add(std::move(tuner));
    pile.add(std::move(player));
    std::string switched;
    pile.connect([&](const std::string& target) { switched = target; });

    // Scène de la pile : 1920 x 1080 unités, soit ici 1024 x 576
    CHECK(pile.width() == 1024 && pile.height() == 576);
    const IRect usbRect = pile.slotRect("usb"), tunerRect = pile.slotRect("radio"), cdRect = pile.slotRect("cd");
    CHECK(usbRect.y < tunerRect.y && tunerRect.y < cdRect.y);
    CHECK(cdRect.y + cdRect.h <= pile.height());
    CHECK(usbRect.w == 1024 && usbRect.h == 160);

    Canvas canvas;
    canvas.resize(pile.width(), pile.height());
    double now = 0;
    const auto step = [&] {
        now += 20;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        pile.update(now);
        return pile.render(canvas, now);
    };
    CHECK(step() == canvas.bounds());
    CHECK(step().empty());
    CHECK(!pile.isOn());

    // Centre d'une commande d'un appareil, dans les coordonnées de la pile
    const auto center = [&](Appliance2d& app, const IRect& slot, const char* command, float& x, float& y) {
        if (app.id() == "cd") {
            const IRect r = dynamic_cast<CdAppliance2d&>(app).view().buttonRect(command);
            x = static_cast<float>(slot.x + r.x + r.w / 2);
            y = static_cast<float>(slot.y + r.y + r.h / 2);
            return !r.empty();
        }
        const nlohmann::json& zones = dynamic_cast<RadioAppliance2d&>(app).assets().description()["zones"];
        for (const nlohmann::json& e : zones["elements_de_la_mise_en_page"]) {
            if (e.value("commande", "") == command) {
                const IRect r = rectFrom(e["rect"]);
                x = static_cast<float>(slot.x + r.x + r.w / 2);
                y = static_cast<float>(slot.y + r.y + r.h / 2);
                return true;
            }
        }
        return false;
    };
    const auto click = [&](float x, float y) {
        pile.pointerDown(x, y);
        pile.pointerUp(x, y);
        for (int i = 0; i < 6; ++i) {
            step();
        }
    };

    float x = 0, y = 0;
    // Un contact sur un pied, un jeu ou une marge n'a pas de destinataire
    pile.pointerDown(40, 2);
    pile.pointerUp(40, 2);
    pile.pointerDown(100, static_cast<float>(cdRect.y + cdRect.h + 2));
    pile.pointerUp(100, static_cast<float>(cdRect.y + cdRect.h + 2));
    CHECK(!pile.isOn());

    // Le lecteur de CD : marche
    Appliance2d* cd = pile.appliance("cd");
    Appliance2d* radio = pile.appliance("radio");
    CHECK(cd && radio);
    CHECK(center(*cd, cdRect, "power", x, y));
    const Image rest = canvas.image();
    click(x, y);
    for (int i = 0; i < 40 && !cd->isOn(); ++i) {
        step();
    }
    CHECK(cd->isOn() && !radio->isOn());
    CHECK(canvas.image().rgba != rest.rgba);

    // Le tuner : marche -> le lecteur de CD s'arrête (une seule sortie audio)
    CHECK(center(*radio, tunerRect, "power", x, y));
    click(x, y);
    for (int i = 0; i < 40 && !radio->isOn(); ++i) {
        step();
    }
    CHECK(radio->isOn());
    for (int i = 0; i < 10; ++i) {
        step();
    }
    CHECK(!cd->isOn());

    // Un appui commencé sur le tuner reste au tuner, même si le doigt glisse sur le lecteur de CD
    pile.pointerDown(x, y);
    pile.pointerMove(x, static_cast<float>(cdRect.y + 20));
    pile.pointerCancel();

    if (const char* dump = std::getenv("FB2D_DUMP_PILE")) {
        stbi_write_png(dump, canvas.width(), canvas.height(), 4, canvas.image().rgba.data(), canvas.width() * 4);
    }
    pile.disconnect();
    return TEST_RESULT();
}
