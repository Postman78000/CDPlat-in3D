// Mise en page portrait du tuner (460 x 1000, téléphone tenu droit), trois façades : bornes, recouvrements, tailles des
// zones tactiles, commandes de la disposition Android (onglets USB et RADIO, mémoires en tuiles,
// lecture, modes, curseur de volume), vignette dans l'afficheur, ni Bluetooth ni CD, popups dans la
// scène
// Exigences couvertes : EF-AND-30, EF-AND-31, EF-AND-69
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

bool within(const Rect& r, const Rect& container) {
    return r.x >= container.x && r.y >= container.y && r.x + r.w <= container.x + container.w &&
           r.y + r.h <= container.y + container.h;
}

// Éléments posés sur la façade : les gravures, les repères et la valeur du volume bordent les autres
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
        // La vignette est posée dans l'afficheur, qu'elle ne compte donc pas comme recouvrement
        const Element* lcd = layout.first(Kind::Lcd);
        const Element* logo = layout.first(Kind::Logo);
        CHECK(lcd && logo && within(logo->rect, lcd->rect));
        for (size_t i = 0; i < layout.elements.size(); ++i) {
            for (size_t j = i + 1; j < layout.elements.size(); ++j) {
                const Element& a = layout.elements[i];
                const Element& b = layout.elements[j];
                if ((a.kind == Kind::Logo && b.kind == Kind::Lcd) || (a.kind == Kind::Lcd && b.kind == Kind::Logo)) {
                    continue;
                }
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
        // Commandes de la disposition Android ; ni Bluetooth ni CD
        for (const char* command : {"usb", "radio", "power", "previous", "play", "next", "stop", "search",
                                    "country", "genre", "eq", "mute", "volume", "preset1", "preset2",
                                    "preset3", "preset4", "preset5", "preset6", "preset7", "preset8"}) {
            bool found = false;
            for (const Element* e : layout.controls()) {
                found = found || e->command == command;
            }
            if (!found) {
                std::fprintf(stderr, "facade %d : commande %s absente\n", facade, command);
            }
            CHECK(found);
        }
        for (const Element& e : layout.elements) {
            CHECK(e.command != "bluetooth" && e.command != "cd");
        }
        // Mémoires en tuiles ; curseur de volume horizontal
        for (const Element& e : layout.elements) {
            if (e.kind == Kind::PresetKey) {
                CHECK(e.led == LedPlace::Tile);
            }
            if (e.kind == Kind::Slider) {
                CHECK(e.rect.w > e.rect.h);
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
            CHECK(std::min(r.w, r.h) >= 24);
            CHECK(inside(r, layout.format));
        }
        // L'ordre de la rangée de lecture
        CHECK(layout.find("previous")->rect.x < layout.find("play")->rect.x &&
              layout.find("play")->rect.x < layout.find("next")->rect.x);
    }
    return TEST_RESULT();
}
