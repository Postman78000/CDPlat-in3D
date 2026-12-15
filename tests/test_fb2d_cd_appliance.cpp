// Lecteur de CD 2D de bout en bout, avec un moteur factice : contacts sur l'image -> commandes du
// moteur et changement d'état de la façade composée (issue #34).
// Exigences couvertes : #34 (points 5, 6 et 7)
#include "test_check.h"

#include "cd_appliance2d.h"
#include "definition_choice.h"

#include <cstdio>
#include <thread>

using namespace fb2d;

namespace {

class MockEngine : public IPlayerEngine {
public:
    std::string commands;
    int standbys{0};
    int vol{100};
    bool muted{false};

    void enterStandby() override { ++standbys; }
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

void click(CdAppliance2d& app, const char* name) {
    const IRect r = app.view().buttonRect(name);
    const float x = static_cast<float>(r.x + r.w / 2), y = static_cast<float>(r.y + r.h / 2);
    app.pointerDown(x, y);
    app.pointerUp(x, y);
}

} // namespace

int main() {
    MockEngine engine;
    CdAppliance2d app(engine, [] {});
    std::string error;
    if (!app.load(CDP_TEST_ASSETS, error)) {
        std::printf("images exportées absentes (%s) : essai ignoré\n", error.c_str());
        return 77;
    }
    std::string switched;
    app.connect([&](const std::string& target) { switched = target; });

    Canvas canvas;
    canvas.resize(app.width(), app.height());
    double now = 0;
    const auto step = [&] {
        now += 20;
        app.update(now);
        return app.render(canvas, now);
    };

    // Appareil éteint : la façade au repos
    CHECK(step() == canvas.bounds());
    CHECK(!app.isOn());
    CHECK(step().empty());
    const Image rest = canvas.image();

    // Bouton marche : l'appareil s'allume, la façade est entièrement redessinée
    click(app, "power");
    IRect dirty;
    for (int i = 0; i < 40 && !app.isOn(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        dirty = dirty.unite(step());
    }
    CHECK(app.isOn());
    dirty = dirty.unite(step());
    CHECK(canvas.image().rgba != rest.rgba);

    // Une touche de transport : la commande part au moteur
    engine.commands.clear();
    app.pointerDown(static_cast<float>(app.view().buttonRect("play").x + 20),
                    static_cast<float>(app.view().buttonRect("play").y + 20));
    const IRect pressedRect = step();
    CHECK(!pressedRect.empty());   // la touche s'enfonce à l'image
    app.pointerUp(static_cast<float>(app.view().buttonRect("play").x + 20),
                  static_cast<float>(app.view().buttonRect("play").y + 20));
    for (int i = 0; i < 5; ++i) {
        step();
    }
    CHECK(!engine.commands.empty());

    // Bouton « tuner » : demande de bascule à l'hôte
    click(app, "tuner");
    for (int i = 0; i < 5; ++i) {
        step();
    }
    CHECK(switched == "radio");

    // Chaque variante exportée (paysage et portrait, 16/9 et 4/3) : la mise en page recalculée par
    // l'interface 2D est celle de l'export, donc toutes les touches tiennent dans l'image et répondent
    const std::vector<Variant> variants = findVariants(CDP_TEST_ROOT, "cd", "champagne");
    CHECK(variants.size() >= 4);
    for (const Variant& v : variants) {
        MockEngine other;
        CdAppliance2d variant(other, [] {});
        CHECK(variant.load(v.folder, error));
        variant.connect([](const std::string&) {});
        CHECK(variant.width() == v.width);
        CHECK(variant.height() == v.height);
        Canvas frame;
        frame.resize(variant.width(), variant.height());
        double t = 0;
        const auto advance = [&] {
            t += 20;
            variant.update(t);
            return variant.render(frame, t);
        };
        advance();
        for (const char* name : {"usb", "tuner", "cd", "bluetooth", "eq", "eject", "previous", "play", "next",
                                 "stop", "mute", "power"}) {
            const IRect r = variant.view().buttonRect(name);
            CHECK(!r.empty());
            CHECK(r.intersect(frame.bounds()) == r);
        }
        const Image before = frame.image();
        click(variant, "power");
        for (int i = 0; i < 40 && !variant.isOn(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            advance();
        }
        CHECK(variant.isOn());
        advance();
        CHECK(frame.image().rgba != before.rgba);
        const IRect cover = variant.view().coverRect();
        CHECK(!cover.empty());
        CHECK(cover.intersect(frame.bounds()) == cover);
    }

    return TEST_RESULT();
}
