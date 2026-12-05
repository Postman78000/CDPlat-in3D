// Adaptation des mises en page à une proportion d'écran quelconque (layout_fit.h, FacadeLayout::fitTo)
// pour toutes les mises en page du tuner (trois façades) et du lecteur USB, standard, portrait et
// large, sur un éventail de proportions d'écran : tous les éléments restent dans la scène, aucun
// n'en recouvre un autre qui ne le recouvrait pas, aucune taille ne change, l'ordre des rangées
// et des colonnes est conservé, les popups restent dans la scène.
// Exigences couvertes : EF-AND-28, EF-AND-63, EF-AND-65
#include "test_check.h"

#include "gles_core/layout_fit.h"
#include "radio/surface/radio_layout.h"
#include "usb/surface/usb_layout.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace cdp3d;

namespace {

// Proportions d'écrans réels : téléphones longs, 20:9, 16:9, 4:3 et carré
const float kAspects[] = {0.40f, 0.45f, 0.50f, 0.5625f, 0.75f, 1.0f, 1.333f,
                          1.6f,  1.78f, 2.0f,  2.17f,   2.4f,  2.8f};

bool overlaps(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w - 1e-3f && b.x < a.x + a.w - 1e-3f && a.y < b.y + b.h - 1e-3f &&
           b.y < a.y + a.h - 1e-3f;
}

bool inside(const Rect& r, SceneFormat f) {
    return r.x >= -1e-3f && r.y >= -1e-3f && r.x + r.w <= f.width + 1e-3f &&
           r.y + r.h <= f.height + 1e-3f;
}

bool sameSize(const Rect& a, const Rect& b) {
    return std::abs(a.w - b.w) < 1e-3f && std::abs(a.h - b.h) < 1e-3f;
}

// Fonctions de vérification communes : une liste d'éléments avant et après l'adaptation
struct Shape {
    std::vector<Rect> rects;
    std::vector<bool> solid;
    std::vector<std::string> ids;
};

void compare(const Shape& before, const Shape& after, SceneFormat base, SceneFormat target,
             const std::string& label) {
    CHECK(before.rects.size() == after.rects.size());
    for (size_t i = 0; i < before.rects.size(); ++i) {
        if (!sameSize(before.rects[i], after.rects[i])) {
            std::fprintf(stderr, "%s : %s change de taille\n", label.c_str(), before.ids[i].c_str());
            CHECK(false);
        }
        if (!inside(after.rects[i], target)) {
            std::fprintf(stderr, "%s : %s sort de la scène\n", label.c_str(), before.ids[i].c_str());
            CHECK(false);
        }
        // Aucun déplacement négatif ni plus grand que l'agrandissement de la scène
        const float dx = after.rects[i].x - before.rects[i].x;
        const float dy = after.rects[i].y - before.rects[i].y;
        CHECK(dx >= -1e-3f && dx <= target.width - base.width + 1e-3f);
        CHECK(dy >= -1e-3f && dy <= target.height - base.height + 1e-3f);
    }
    for (size_t i = 0; i < before.rects.size(); ++i) {
        for (size_t j = i + 1; j < before.rects.size(); ++j) {
            if (before.solid[i] && before.solid[j] && !overlaps(before.rects[i], before.rects[j]) &&
                overlaps(after.rects[i], after.rects[j])) {
                std::fprintf(stderr, "%s : %s recouvre %s\n", label.c_str(), before.ids[i].c_str(),
                             before.ids[j].c_str());
                CHECK(false);
            }
        }
    }
}

bool radioSolid(const radio3d::Element& e) {
    using radio3d::Kind;
    switch (e.kind) {
    case Kind::Plate: case Kind::Screw: case Kind::Engraving: case Kind::Network:
    case Kind::StreamFlags: case Kind::Dial: case Kind::Led: case Kind::VolumeValue:
        return false;
    default:
        return true;
    }
}

bool usbSolid(const usbsurf::Element& e) {
    return e.kind != usbsurf::Kind::Plate && e.kind != usbsurf::Kind::Screw &&
           e.kind != usbsurf::Kind::Engraving;
}

Shape shapeOf(const radio3d::FacadeLayout& layout) {
    Shape s;
    for (const radio3d::Element& e : layout.elements) {
        s.rects.push_back(e.rect);
        s.solid.push_back(radioSolid(e));
        s.ids.push_back(e.id);
    }
    return s;
}

Shape shapeOf(const usbsurf::FacadeLayout& layout) {
    Shape s;
    for (const usbsurf::Element& e : layout.elements) {
        s.rects.push_back(e.rect);
        s.solid.push_back(usbSolid(e));
        s.ids.push_back(e.id);
    }
    return s;
}

void checkRadio(const std::string& json, int facade, const std::string& name) {
    std::string error;
    radio3d::FacadeLayout base;
    CHECK(radio3d::parseFacadeLayout(json, facade, base, error));
    const Shape before = shapeOf(base);
    for (const float aspect : kAspects) {
        radio3d::FacadeLayout layout = base;
        const SceneFormat target = fitFormat(base.format, aspect);
        layout.fitTo(target);
        const std::string label = "tuner " + name + " façade " + std::to_string(facade) +
                                  " 1:" + std::to_string(1.0f / aspect);
        CHECK(layout.format.width >= base.format.width - 1e-3f);
        compare(before, shapeOf(layout), base.format, target, label);
        const radio3d::PopupLayout& p = layout.popups;
        for (const Rect* r : {&p.countryPanel, &p.countryTitle, &p.decoderPanel, &p.decoderText,
                              &p.decoderOk, &p.searchInfo, &p.searchGrid}) {
            if (!inside(*r, target)) {
                std::fprintf(stderr, "%s : popup hors de la scène\n", label.c_str());
                CHECK(false);
            }
        }
    }
}

void checkUsb(const std::string& json, const std::string& name) {
    std::string error;
    usbsurf::FacadeLayout base;
    CHECK(usbsurf::parseFacadeLayout(json, base, error));
    const Shape before = shapeOf(base);
    for (const float aspect : kAspects) {
        usbsurf::FacadeLayout layout = base;
        const SceneFormat target = fitFormat(base.format, aspect);
        layout.fitTo(target);
        const std::string label = "USB " + name + " 1:" + std::to_string(1.0f / aspect);
        compare(before, shapeOf(layout), base.format, target, label);
        CHECK(inside(layout.slider.zone, target) && inside(layout.slider.groove, target));
        CHECK(sameSize(layout.slider.zone, base.slider.zone));
        // Le curseur et sa rainure suivent ensemble
        CHECK(std::abs((layout.slider.groove.x - layout.slider.zone.x) -
                       (base.slider.groove.x - base.slider.zone.x)) < 1e-3f);
        CHECK(std::abs((layout.slider.groove.y - layout.slider.zone.y) -
                       (base.slider.groove.y - base.slider.zone.y)) < 1e-3f);
    }
}

// fitFormat et fitLayout sur des éléments simples
void checkCore() {
    for (const SceneFormat base : {kStandardFormat, kPortraitFormat, kWideFormat}) {
        for (const float aspect : kAspects) {
            const SceneFormat f = fitFormat(base, aspect);
            CHECK(std::abs(f.width / f.height - aspect) < 1e-3f * aspect + 1e-4f ||
                  (f.width == base.width && f.height == base.height));
            CHECK(f.width >= base.width - 1e-3f && f.height >= base.height - 1e-3f);
            // Une seule direction est agrandie
            CHECK(std::abs(f.width - base.width) < 1e-3f || std::abs(f.height - base.height) < 1e-3f);
        }
        CHECK(fitFormat(base, 0.0f).width == base.width);
    }

    // Trois rangées : la première reste en haut, la dernière descend de tout l'agrandissement,
    // celle du milieu de la moitié ; la largeur est partagée
    Rect top{10, 10, 50, 20}, middle{10, 100, 50, 20}, bottom{10, 190, 50, 20};
    Rect screw{2, 2, 8, 8}, screwDown{190, 190, 8, 8};
    std::vector<FitItem> items = {{&top, false, false}, {&middle, false, false}, {&bottom, false, false},
                                  {&screw, false, true}, {&screwDown, false, true}};
    fitLayout(items, {200, 200}, {260, 300});
    CHECK(top.x == 40 && top.y == 10);
    CHECK(std::abs(middle.y - 150) < 1e-3f && std::abs(bottom.y - 290) < 1e-3f);
    CHECK(screw.x == 2 && screw.y == 2);                       // coin haut gauche : immobile
    CHECK(screwDown.x == 250 && screwDown.y == 290);           // coin bas droit : suit le coin

    // Un élément posé dans une plaque la suit, même s'il se trouve dans une autre rangée apparente
    Rect plate{0, 20, 200, 100}, key{20, 40, 30, 30}, lower{0, 160, 200, 30};
    items = {{&plate, true, false}, {&key, false, false}, {&lower, false, false}};
    fitLayout(items, {200, 200}, {200, 300});
    CHECK(std::abs((key.y - plate.y) - 20) < 1e-3f);
    CHECK(std::abs(lower.y - 260) < 1e-3f);

    // Une rangée unique est centrée
    Rect only{10, 10, 20, 20};
    items = {{&only, false, false}};
    fitLayout(items, {100, 100}, {100, 200});
    CHECK(std::abs(only.y - 60) < 1e-3f);

    // Cible plus petite ou égale : rien ne bouge
    Rect fixed{5, 5, 10, 10};
    items = {{&fixed, false, false}};
    fitLayout(items, {100, 100}, {100, 100});
    CHECK(fixed.x == 5 && fixed.y == 5);
}

} // namespace

int main() {
    checkCore();
    for (int facade = 1; facade <= 3; ++facade) {
        checkRadio(radio3d::builtInLayoutJson(), facade, "standard");
        checkRadio(radio3d::builtInPortraitLayoutJson(), facade, "portrait");
        checkRadio(radio3d::builtInWideLayoutJson(), facade, "large");
    }
    checkUsb(usbsurf::builtInLayoutJson(), "standard");
    checkUsb(usbsurf::builtInPortraitLayoutJson(), "portrait");
    checkUsb(usbsurf::builtInWideLayoutJson(), "large");
    return TEST_RESULT();
}
