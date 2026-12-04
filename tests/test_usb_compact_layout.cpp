// Mise en page compacte du lecteur USB (1920 x 300) : bornes, recouvrements, blocs et échange
// main gauche. Mise en page standard intacte.
// Exigences couvertes : EF-MEP-01
#include "test_check.h"

#include "usb/surface/usb_layout.h"

#include <cmath>
#include <string>

using namespace usbsurf;

namespace {

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool same(const Rect& a, const Rect& b) {
    return std::abs(a.x - b.x) < 1e-3f && std::abs(a.y - b.y) < 1e-3f && std::abs(a.w - b.w) < 1e-3f &&
           std::abs(a.h - b.h) < 1e-3f;
}

// Éléments posés sur la façade : la plaque, les vis et les gravures recouvrent ou bordent les autres
bool solid(const Element& e) {
    return e.kind != Kind::Plate && e.kind != Kind::Screw && e.kind != Kind::Engraving;
}

void checkScene(const FacadeLayout& l, const char* what) {
    const float w = l.format.width;
    const float h = l.format.height;
    for (const Element& e : l.elements) {
        CHECK(e.rect.x >= 0 && e.rect.y >= 0 && e.rect.x + e.rect.w <= w && e.rect.y + e.rect.h <= h);
        const BlockSpan* span = e.block == Block::Controls   ? &l.controlsSpan
                                : e.block == Block::Displays ? &l.displaysSpan : nullptr;
        if (span) {
            CHECK(e.rect.x >= span->x - 1e-3f && e.rect.x + e.rect.w <= span->x + span->width + 1e-3f);
        }
    }
    for (const Rect* r : {&l.slider.zone, &l.slider.groove, &l.slider.mute}) {
        if (r->w <= 0) {
            continue;   // touche muet sous le curseur absente en compact
        }
        CHECK(r->x >= l.displaysSpan.x && r->x + r->w <= l.displaysSpan.x + l.displaysSpan.width);
    }
    for (size_t i = 0; i < l.elements.size(); ++i) {
        for (size_t j = i + 1; j < l.elements.size(); ++j) {
            if (solid(l.elements[i]) && solid(l.elements[j]) &&
                overlaps(l.elements[i].rect, l.elements[j].rect)) {
                std::fprintf(stderr, "%s : %s recouvre %s\n", what, l.elements[i].id.c_str(),
                             l.elements[j].id.c_str());
                CHECK(false);
            }
        }
        if (solid(l.elements[i])) {
            CHECK(!overlaps(l.elements[i].rect, l.slider.zone));
        }
    }
    // Zone tactile minimale : 96 x 96 pour un bouton, 44 pour le curseur (§7.2)
    for (const Element* e : l.controls()) {
        if (e->kind == Kind::Key && e->rect.h > 100) {
            CHECK(e->rect.w >= 96 && e->rect.h >= 96);
        }
    }
    CHECK(std::min(l.slider.zone.w, l.slider.zone.h) >= 44);
}

} // namespace

int main() {
    FacadeLayout layout;
    std::string error;
    CHECK(parseFacadeLayout(builtInCompactLayoutJson(), layout, error));
    CHECK(error.empty());
    CHECK(layout.format.width == 1920 && layout.format.height == 300);
    CHECK(layout.controlsSpan.width > 0 && layout.displaysSpan.width > 0);
    CHECK(layout.controlsSpan.x + layout.controlsSpan.width <= layout.displaysSpan.x);
    checkScene(layout, "main droite");
    for (const Element& e : layout.elements) {
        if (e.block == Block::Controls) {
            CHECK(e.rect.x + e.rect.w <= layout.displaysSpan.x);
        }
    }
    // Les touches de bascule et la rangée de boutons sont dans les commandes, la pochette et
    // l'afficheur dans les afficheurs
    CHECK(layout.find("bluetooth")->block == Block::Controls);
    CHECK(layout.find("lecture")->block == Block::Controls);
    CHECK(layout.first(Kind::Lcd)->block == Block::Displays);
    CHECK(layout.first(Kind::Cover)->block == Block::Displays);

    const FacadeLayout original = layout;
    swapBlocks(layout);
    checkScene(layout, "main gauche");
    CHECK(layout.displaysSpan.x == original.controlsSpan.x);
    CHECK(layout.controlsSpan.x + layout.controlsSpan.width ==
          original.displaysSpan.x + original.displaysSpan.width);
    for (size_t i = 0; i < layout.elements.size(); ++i) {
        const Rect& a = original.elements[i].rect;
        const Rect& b = layout.elements[i].rect;
        CHECK(a.w == b.w && a.h == b.h && a.y == b.y);   // seule l'abscisse change
    }
    // L'ordre des boutons de la rangée est conservé, rien n'est retourné
    CHECK(layout.find("precedent")->rect.x < layout.find("lecture")->rect.x &&
          layout.find("lecture")->rect.x < layout.find("suivant")->rect.x);
    // Involution
    swapBlocks(layout);
    for (size_t i = 0; i < layout.elements.size(); ++i) {
        CHECK(same(layout.elements[i].rect, original.elements[i].rect));
    }
    CHECK(same(layout.slider.zone, original.slider.zone) && same(layout.slider.mute, original.slider.mute));

    // Mise en page standard : 1024 x 600, sans blocs, l'échange ne fait rien
    FacadeLayout standard;
    CHECK(parseFacadeLayout(builtInLayoutJson(), standard, error));
    CHECK(standard.format.width == 1024 && standard.format.height == 600);
    CHECK(standard.controlsSpan.width == 0 && standard.displaysSpan.width == 0);
    const FacadeLayout kept = standard;
    swapBlocks(standard);
    for (size_t i = 0; i < standard.elements.size(); ++i) {
        CHECK(same(standard.elements[i].rect, kept.elements[i].rect));
    }
    CHECK(same(standard.slider.zone, kept.slider.zone));
    return TEST_RESULT();
}
