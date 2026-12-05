// Mise en page portrait du tuner (600 x 1024, téléphone tenu droit), trois façades : bornes,
// recouvrements, tailles des zones tactiles, mêmes commandes qu'en standard (sauf la touche CD),
// popups dans la scène
// Exigences couvertes : EF-AND-30, EF-AND-31
#include "test_check.h"

#include "radio/surface/radio_layout.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace radio3d;

namespace {

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool inside(const Rect& r, cdp3d::SceneFormat f) {
    return r.x >= 0 && r.y >= 0 && r.x + r.w <= f.width + 1e-3f && r.y + r.h <= f.height + 1e-3f;
}

// Éléments posés sur la façade : la plaque, les vis, les gravures et les repères recouvrent ou
// bordent les autres
bool solid(const Element& e) {
    switch (e.kind) {
    case Kind::Plate:
    case Kind::Screw:
    case Kind::Engraving:
    case Kind::Network:
    case Kind::StreamFlags:
    case Kind::Dial:
    case Kind::Led:
    case Kind::VolumeValue:
        return false;
    default:
        return true;
    }
}

} // namespace

int main() {
    std::string error;
    for (int facade = 1; facade <= 3; ++facade) {
        FacadeLayout layout;
        CHECK(parseFacadeLayout(builtInPortraitLayoutJson(), facade, layout, error));
        CHECK(layout.format.width == cdp3d::kPortraitFormat.width &&
              layout.format.height == cdp3d::kPortraitFormat.height);
        CHECK(layout.controlsSpan.width == 0 && layout.displaysSpan.width == 0);
        for (const Element& e : layout.elements) {
            if (!inside(e.rect, layout.format)) {
                std::fprintf(stderr, "facade %d : %s hors de la scène\n", facade, e.id.c_str());
                CHECK(false);
            }
        }
        for (size_t i = 0; i < layout.elements.size(); ++i) {
            for (size_t j = i + 1; j < layout.elements.size(); ++j) {
                const Element& a = layout.elements[i];
                const Element& b = layout.elements[j];
                if (solid(a) && solid(b) && overlaps(a.rect, b.rect)) {
                    std::fprintf(stderr, "facade %d : %s recouvre %s\n", facade, a.id.c_str(), b.id.c_str());
                    CHECK(false);
                }
            }
        }
        // Zones tactiles : au moins celles du format standard (28 unités)
        for (const Element* e : layout.controls()) {
            CHECK(std::min(e->rect.w, e->rect.h) >= 28);
        }
        // Les commandes du format standard, sauf la touche CD (pas de lecteur optique sur Android)
        FacadeLayout standard;
        CHECK(parseFacadeLayout(builtInLayoutJson(), facade, standard, error));
        for (const Element* e : standard.controls()) {
            const Element* portrait = layout.find(e->id);
            if (e->command == "cd") {
                CHECK(portrait == nullptr);
                continue;
            }
            if (!portrait) {
                std::fprintf(stderr, "facade %d : %s absent\n", facade, e->id.c_str());
            }
            CHECK(portrait != nullptr && portrait->command == e->command);
        }
        // Textes : les mêmes qu'en format standard (aucun texte propre au portrait)
        for (const Element& e : layout.elements) {
            const Element* reference = standard.find(e.id);
            if (reference) {
                CHECK(e.text == reference->text);
            }
        }
        // Popups : dans la scène ; le clavier de recherche garde des touches touchables
        const PopupLayout& p = layout.popups;
        for (const Rect* r : {&p.countryPanel, &p.countryTitle, &p.decoderPanel, &p.decoderText,
                              &p.decoderOk, &p.searchInfo, &p.searchGrid}) {
            CHECK(inside(*r, layout.format));
        }
        CHECK(p.line(p.lines - 1).y + p.line(p.lines - 1).h <= p.countryPanel.y + p.countryPanel.h);
        for (int key = 0; key < kSearchKeys; ++key) {
            const Rect r = searchKey(p, key);
            CHECK(std::min(r.w, r.h) >= 30);
            CHECK(inside(r, layout.format));
        }
        // L'ordre de la rangée de lecture est celui du format standard
        CHECK(layout.find("previous")->rect.x < layout.find("play")->rect.x &&
              layout.find("play")->rect.x < layout.find("next")->rect.x);
    }
    return TEST_RESULT();
}
