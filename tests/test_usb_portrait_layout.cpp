// Mise en page portrait du lecteur USB (600 x 1024, téléphone tenu droit) : bornes,
// recouvrements, tailles des zones tactiles, mêmes commandes qu'en standard (sauf la bascule vers
// le lecteur de CD)
// Exigences couvertes : EF-AND-30, EF-AND-31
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

// Éléments posés sur la façade : la plaque, les vis et les gravures recouvrent ou bordent les autres
bool solid(const Element& e) {
    return e.kind != Kind::Plate && e.kind != Kind::Screw && e.kind != Kind::Engraving;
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
    for (size_t i = 0; i < layout.elements.size(); ++i) {
        for (size_t j = i + 1; j < layout.elements.size(); ++j) {
            if (solid(layout.elements[i]) && solid(layout.elements[j]) &&
                overlaps(layout.elements[i].rect, layout.elements[j].rect)) {
                std::fprintf(stderr, "%s recouvre %s\n", layout.elements[i].id.c_str(),
                             layout.elements[j].id.c_str());
                CHECK(false);
            }
        }
        if (solid(layout.elements[i])) {
            CHECK(!overlaps(layout.elements[i].rect, layout.slider.zone));
        }
    }
    // Zones tactiles : celles du format standard
    for (const Element* e : layout.controls()) {
        CHECK(std::min(e->rect.w, e->rect.h) >= 30);
    }
    CHECK(std::min(layout.slider.zone.w, layout.slider.zone.h) >= 44);

    // Les commandes du format standard, sauf la bascule vers le lecteur de CD
    FacadeLayout standard;
    CHECK(parseFacadeLayout(builtInLayoutJson(), standard, error));
    for (const Element* e : standard.controls()) {
        const Element* portrait = layout.find(e->id);
        if (e->command == "switch:cd") {
            CHECK(portrait == nullptr);
            continue;
        }
        if (!portrait) {
            std::fprintf(stderr, "%s absent\n", e->id.c_str());
        }
        CHECK(portrait != nullptr && portrait->command == e->command && portrait->text == e->text);
    }
    // Afficheur : même taille qu'en standard, ses réglages (marges, lignes) restent valables
    CHECK(layout.first(Kind::Lcd)->rect.w == standard.first(Kind::Lcd)->rect.w &&
          layout.first(Kind::Lcd)->rect.h == standard.first(Kind::Lcd)->rect.h);
    CHECK(layout.find("precedent")->rect.x < layout.find("lecture")->rect.x &&
          layout.find("lecture")->rect.x < layout.find("suivant")->rect.x);
    return TEST_RESULT();
}
