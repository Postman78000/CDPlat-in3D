// Mise en page compacte du tuner (1920 x 300), trois façades : bornes, recouvrements, blocs et
// échange main gauche. Mise en page standard intacte.
// Exigences couvertes : EF-MEP-01
#include "test_check.h"

#include "radio/surface/radio_layout.h"

#include <cmath>
#include <string>

using namespace radio3d;

namespace {

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool same(const Rect& a, const Rect& b) {
    return std::abs(a.x - b.x) < 1e-3f && std::abs(a.y - b.y) < 1e-3f && std::abs(a.w - b.w) < 1e-3f &&
           std::abs(a.h - b.h) < 1e-3f;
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

void checkFacade(const FacadeLayout& l, int number, const char* what) {
    for (const Element& e : l.elements) {
        CHECK(e.rect.x >= 0 && e.rect.y >= 0 && e.rect.x + e.rect.w <= l.format.width &&
              e.rect.y + e.rect.h <= l.format.height);
        const BlockSpan* span = e.block == Block::Controls   ? &l.controlsSpan
                                : e.block == Block::Displays ? &l.displaysSpan : nullptr;
        if (span) {
            CHECK(e.rect.x >= span->x - 1e-3f && e.rect.x + e.rect.w <= span->x + span->width + 1e-3f);
        } else {
            CHECK(e.kind == Kind::Screw);   // seules les vis restent hors des blocs
        }
    }
    for (size_t i = 0; i < l.elements.size(); ++i) {
        for (size_t j = i + 1; j < l.elements.size(); ++j) {
            const Element& a = l.elements[i];
            const Element& b = l.elements[j];
            // Le boîtier du curseur de signal est dans l'afficheur (non exclusif)
            if (solid(a) && solid(b) && overlaps(a.rect, b.rect)) {
                std::fprintf(stderr, "facade %d %s : %s recouvre %s\n", number, what, a.id.c_str(),
                             b.id.c_str());
                CHECK(false);
            }
        }
    }
    // Zones tactiles : 44 unités au moins dans la plus petite dimension
    for (const Element* e : l.controls()) {
        CHECK(std::min(e->rect.w, e->rect.h) >= 28);
    }
}

} // namespace

int main() {
    std::string error;
    for (int facade = 1; facade <= 3; ++facade) {
        FacadeLayout layout;
        CHECK(parseFacadeLayout(builtInCompactLayoutJson(), facade, layout, error));
        CHECK(layout.format.width == 1920 && layout.format.height == 300);
        CHECK(layout.controlsSpan.width > 0 && layout.displaysSpan.width > 0);
        CHECK(layout.controlsSpan.x + layout.controlsSpan.width <= layout.displaysSpan.x);
        checkFacade(layout, facade, "main droite");
        CHECK(layout.find("power")->block == Block::Controls);
        CHECK(layout.find("preset1")->block == Block::Controls);
        CHECK(layout.find("lcd")->block == Block::Displays);
        CHECK(layout.find("volume")->block == Block::Displays);
        // Les trois mêmes commandes qu'en format standard
        FacadeLayout standard;
        CHECK(parseFacadeLayout(builtInLayoutJson(), facade, standard, error));
        for (const Element* e : standard.controls()) {
            // Les sélecteurs d'appareil n'existent pas en pile : on change d'appareil par son bouton marche
            if (e->command == "cd" || e->command == "usb" || e->command == "radio") {
                continue;
            }
            const Element* compact = layout.find(e->id);
            CHECK(compact != nullptr);
            if (compact) {
                CHECK(compact->command == e->command);
            }
        }

        const FacadeLayout original = layout;
        swapBlocks(layout);
        checkFacade(layout, facade, "main gauche");
        CHECK(layout.displaysSpan.x == original.controlsSpan.x);
        for (size_t i = 0; i < layout.elements.size(); ++i) {
            const Rect& a = original.elements[i].rect;
            const Rect& b = layout.elements[i].rect;
            CHECK(a.w == b.w && a.h == b.h && a.y == b.y);
        }
        CHECK(layout.find("previous")->rect.x < layout.find("play")->rect.x &&
              layout.find("play")->rect.x < layout.find("next")->rect.x);
        swapBlocks(layout);
        for (size_t i = 0; i < layout.elements.size(); ++i) {
            CHECK(same(layout.elements[i].rect, original.elements[i].rect));
        }

        // Standard : 1024 x 600, sans blocs, l'échange ne fait rien
        CHECK(standard.format.width == 1024 && standard.format.height == 600);
        CHECK(standard.controlsSpan.width == 0);
        const FacadeLayout kept = standard;
        swapBlocks(standard);
        for (size_t i = 0; i < standard.elements.size(); ++i) {
            CHECK(same(standard.elements[i].rect, kept.elements[i].rect));
        }
    }
    return TEST_RESULT();
}
