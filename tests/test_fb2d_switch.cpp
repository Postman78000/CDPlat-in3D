// Mode un appareil à la fois (issue #34) : choix d'appareil, marche, contacts et image affichée,
// avec des appareils factices (ni images exportées, ni son, ni réseau).
// Exigences couvertes : #34 (bascule entre appareils en 2D)
#include "test_check.h"

#include "switch_appliance2d.h"

using namespace fb2d;

namespace {

class Fake : public Appliance2d {
public:
    Fake(std::string id, int w, int h, uint8_t shade) : id_(std::move(id)), w_(w), h_(h), shade_(shade) {}
    int width() const override { return w_; }
    int height() const override { return h_; }
    void connect(std::function<void(const std::string&)> f) override { ask = std::move(f); }
    std::string id() const override { return id_; }
    bool isOn() const override { return on; }
    void activate() override { on = true; ++activated; }
    void activateIdle() override { on = true; ++idle; }
    void deactivate() override { on = false; }
    void pointerDown(float x, float y) override { ++downs; lastX = x; lastY = y; }
    void pointerMove(float, float) override {}
    void pointerUp(float, float) override { ++ups; }
    void pointerCancel() override {}
    void wheel(float, float, int) override {}
    void key(const std::string&, bool) override { ++keys; }
    bool update(double) override {
        if (!later.empty()) {   // comme un contrôleur : la demande part pendant son avancement
            const std::string target = std::move(later);
            later.clear();
            ask(target);
        }
        return false;
    }
    IRect render(Canvas& canvas, double) override {
        if (drawn) {
            return {};
        }
        drawn = true;
        canvas.fill(canvas.bounds(), shade_, shade_, shade_);
        return canvas.bounds();
    }
    bool needsFrame() const override { return false; }
    bool quitRequested() const override { return false; }
    void invalidate() override { drawn = false; }

    std::function<void(const std::string&)> ask;
    std::string later;
    bool on{false}, drawn{false};
    int activated{0}, idle{0}, downs{0}, ups{0}, keys{0};
    float lastX{0}, lastY{0};

private:
    std::string id_;
    int w_, h_;
    uint8_t shade_;
};

} // namespace

int main() {
    SwitchAppliance2d set;   // sans fichier d'état
    auto cdOwned = std::make_unique<Fake>("cd", 100, 60, 10);
    auto radioOwned = std::make_unique<Fake>("radio", 100, 60, 20);
    auto usbOwned = std::make_unique<Fake>("usb", 80, 40, 30);
    Fake *cd = cdOwned.get(), *radio = radioOwned.get(), *usb = usbOwned.get();
    set.add(std::move(cdOwned));
    set.add(std::move(radioOwned));
    set.add(std::move(usbOwned));
    std::string other;
    set.connect([&](const std::string& target) { other = target; });
    CHECK(set.width() == 100 && set.height() == 60);
    CHECK(set.id() == "cd");

    Canvas canvas;
    canvas.resize(set.width(), set.height());
    const auto pixel = [&](int x, int y) { return static_cast<int>(canvas.image().at(x, y)[0]); };
    CHECK(set.render(canvas, 0) == canvas.bounds());
    CHECK(pixel(50, 30) == 10);

    // Appareil en marche : la bascule l'éteint et met l'autre en marche
    set.activate();
    cd->later = "radio";
    set.pointerDown(5, 5);
    CHECK(cd->downs == 1);
    CHECK(set.update(10));
    CHECK(set.id() == "radio");
    CHECK(!cd->on && radio->on && radio->activated == 1);
    set.pointerUp(5, 5);   // l'appui était sur le lecteur de CD : rien pour le tuner
    CHECK(radio->ups == 0);
    CHECK(set.render(canvas, 20) == canvas.bounds());
    CHECK(pixel(50, 30) == 20);
    set.key("play", false);
    CHECK(radio->keys == 1 && cd->keys == 0);

    // Image plus petite : centrée, contacts ramenés à ses coordonnées, bords noirs
    radio->later = "usb";
    set.update(30);
    CHECK(set.id() == "usb");
    set.render(canvas, 40);
    CHECK(pixel(50, 30) == 30);
    CHECK(pixel(2, 2) == 0);
    set.pointerDown(15, 12);
    CHECK(usb->lastX == 5 && usb->lastY == 2);

    // Appareil affiché éteint : le choix en affiche un autre, sous tension sans lecture
    set.deactivate();
    CHECK(!set.isOn());
    usb->later = "cd";
    set.update(50);
    CHECK(set.id() == "cd" && cd->on && cd->idle == 1);
    // Le choix de l'appareil déjà affiché et éteint le met sous tension
    set.deactivate();
    cd->later = "cd";
    set.update(60);
    CHECK(set.id() == "cd" && cd->idle == 2);
    // En marche, le même choix ne change rien
    cd->later = "cd";
    set.update(70);
    CHECK(cd->on && cd->idle == 2 && cd->activated == 1);

    // Les autres demandes remontent à l'hôte
    cd->later = "eq";
    set.update(80);
    CHECK(other == "eq" && set.id() == "cd");
    return TEST_RESULT();
}
