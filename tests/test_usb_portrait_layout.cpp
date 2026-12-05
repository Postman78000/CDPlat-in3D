// Mise en page portrait du lecteur USB (460 x 1000, téléphone tenu droit) : bornes, recouvrements, tailles des zones
// tactiles, commandes de la disposition Android (onglets USB et RADIO, lecture, modes, curseur de
// volume horizontal), afficheur riche avec la pochette dedans, liste À SUIVRE, ni Bluetooth ni CD
// Exigences couvertes : EF-AND-30, EF-AND-31, EF-AND-69
#include "test_check.h"

#include "usb/surface/usb_layout.h"

#include <cstdio>
#include <string>

using namespace usbsurf;

namespace {

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool inside(const Rect& r, cdp3d::SceneFormat f) {
    return r.x >= 0 && r.y >= 0 && r.x + r.w <= f.width + 1e-3f && r.y + r.h <= f.height + 1e-3f;
}

bool within(const Rect& r, const Rect& container) {
    return r.x >= container.x && r.y >= container.y && r.x + r.w <= container.x + container.w &&
           r.y + r.h <= container.y + container.h;
}

// Éléments posés sur la façade : les gravures et la valeur du volume bordent les autres
bool solid(const Element& e) {
    return e.kind != Kind::Plate && e.kind != Kind::Screw && e.kind != Kind::Engraving &&
           e.kind != Kind::VolumeValue;
}

} // namespace

int main() {
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInPortraitLayoutJson(), layout, error));
    CHECK(error.empty());
    CHECK(layout.format.width == cdp3d::kPortraitFormat.width &&
          layout.format.height == cdp3d::kPortraitFormat.height);
    CHECK(layout.controlsSpan.width == 0 && layout.displaysSpan.width == 0);
    for (const Element& e : layout.elements) {
        CHECK(inside(e.rect, layout.format));
    }
    CHECK(inside(layout.slider.zone, layout.format) && inside(layout.slider.groove, layout.format));
    // La pochette est une vignette posée dans l'afficheur riche
    const Element* lcd = layout.first(Kind::Lcd);
    const Element* cover = layout.first(Kind::Cover);
    CHECK(lcd && cover && layout.lcd.rich && within(cover->rect, lcd->rect));
    CHECK(layout.lcd.spectrum.w > 0 && layout.lcd.progress.w > 0);
    for (size_t i = 0; i < layout.elements.size(); ++i) {
        for (size_t j = i + 1; j < layout.elements.size(); ++j) {
            const Element& a = layout.elements[i];
            const Element& b = layout.elements[j];
            if ((a.kind == Kind::Lcd && b.kind == Kind::Cover) || (a.kind == Kind::Cover && b.kind == Kind::Lcd)) {
                continue;
            }
            if (solid(a) && solid(b) && overlaps(a.rect, b.rect)) {
                std::fprintf(stderr, "%s recouvre %s\n", a.id.c_str(), b.id.c_str());
                CHECK(false);
            }
        }
        if (solid(layout.elements[i])) {
            CHECK(!overlaps(layout.elements[i].rect, layout.slider.zone));
            CHECK(!overlaps(layout.elements[i].rect, layout.slider.mute));
        }
    }
    // Zones tactiles
    for (const Element* e : layout.controls()) {
        CHECK(std::min(e->rect.w, e->rect.h) >= 30);
    }
    CHECK(std::min(layout.slider.zone.w, layout.slider.zone.h) >= 40);
    CHECK(layout.slider.horizontal() && layout.slider.hasMute());

    // Commandes de la disposition Android ; ni Bluetooth ni CD
    for (const char* command : {"source", "switch:radio", "power", "previous", "play", "next", "stop",
                                "shuffle", "repeat", "navigate", "eq"}) {
        if (!layout.byCommand(command)) {
            std::fprintf(stderr, "commande %s absente\n", command);
        }
        CHECK(layout.byCommand(command) != nullptr);
    }
    for (const Element& e : layout.elements) {
        CHECK(e.command != "bluetooth" && e.command != "switch:cd");
    }
    // Liste À SUIVRE et valeur du volume
    const Element* queue = layout.first(Kind::Queue);
    CHECK(queue != nullptr && queue->rows >= 3);
    CHECK(layout.first(Kind::VolumeValue) != nullptr);
    CHECK(layout.find("precedent")->rect.x < layout.find("lecture")->rect.x &&
          layout.find("lecture")->rect.x < layout.find("suivant")->rect.x);
    return TEST_RESULT();
}
