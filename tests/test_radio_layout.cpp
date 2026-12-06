// Mise en page des trois façades : mêmes commandes, éléments dans la scène,
// zones de contact sans chevauchement, configuration bornée
// Exigences couvertes : EF-MEP-01, EF-MEP-02
#include "test_check.h"

#include "radio/surface/radio_layout.h"
#include "core/radio_gauge.h"
#include "radio/surface/radio_popup.h"
#include "gles_core/texgen.h"

#include <cmath>
#include <cstdio>
#include <set>

using namespace radio3d;

namespace {

// Deux zones de contact se recouvrent-elles ? Disques traités comme tels
bool overlaps(const Element& a, const Element& b) {
    const auto circleRect = [](const Element& circle, const Rect& r) {
        const float x = std::fmin(std::fmax(circle.rect.cx(), r.x), r.x + r.w);
        const float y = std::fmin(std::fmax(circle.rect.cy(), r.y), r.y + r.h);
        return std::hypot(circle.rect.cx() - x, circle.rect.cy() - y) < circle.radius - 0.01f;
    };
    if (a.round() && b.round()) {
        return std::hypot(a.rect.cx() - b.rect.cx(), a.rect.cy() - b.rect.cy()) <
               a.radius + b.radius - 0.01f;
    }
    if (a.round()) {
        return circleRect(a, b.rect);
    }
    if (b.round()) {
        return circleRect(b, a.rect);
    }
    return a.rect.x < b.rect.x + b.rect.w - 0.01f && b.rect.x < a.rect.x + a.rect.w - 0.01f &&
           a.rect.y < b.rect.y + b.rect.h - 0.01f && b.rect.y < a.rect.y + a.rect.h - 0.01f;
}

} // namespace

int main() {
    std::string error;
    for (int facade = 1; facade <= 3; ++facade) {
        FacadeLayout layout;
        CHECK(parseFacadeLayout(builtInLayoutJson(), facade, layout, error));
        std::set<std::string> commands;
        const std::vector<const Element*> controls = layout.controls();
        for (const Element* control : controls) {
            CHECK(!control->command.empty());
            CHECK(commands.insert(control->command).second);   // une commande, un élément
        }
        // Mêmes commandes sur les trois façades (§2.4) ; STATION en plus sur les
        // façades 2 et 3
        std::set<std::string> expected = {"power", "cd",   "usb",  "country", "previous",
                                          "next",  "play", "stop", "mute",    "volume", "bluetooth", "search", "eq",
                                          "radio"};
        for (int i = 1; i <= 8; ++i) {
            expected.insert("preset" + std::to_string(i));
        }
        if (facade != 1) {
            expected.insert("station");
        }
        CHECK(commands == expected);
        for (size_t i = 0; i < controls.size(); ++i) {
            for (size_t j = i + 1; j < controls.size(); ++j) {
                if (overlaps(*controls[i], *controls[j])) {
                    std::fprintf(stderr, "facade %d : %s recouvre %s\n", facade,
                                 controls[i]->id.c_str(), controls[j]->id.c_str());
                    ++g_testFailures;
                }
            }
        }
        for (const Element& e : layout.elements) {
            CHECK(e.rect.x >= 0 && e.rect.y >= 0 && e.rect.x + e.rect.w <= 1024.01f &&
                  e.rect.y + e.rect.h <= 600.01f);
            if (!e.icon.empty()) {
                CHECK(cdp3d::radioIconIndex(e.icon) >= 0);
            }
        }
        // Les afficheurs et instruments ne recouvrent aucune commande
        for (const Element& e : layout.elements) {
            if (e.kind != Kind::Lcd && e.kind != Kind::Logo && e.kind != Kind::VuMeter) {
                continue;
            }
            for (const Element* control : controls) {
                if (overlaps(e, *control)) {
                    std::fprintf(stderr, "facade %d : %s recouvre %s\n", facade, e.id.c_str(),
                                 control->id.c_str());
                    ++g_testFailures;
                }
            }
        }
        const Element* lcd = layout.first(Kind::Lcd);
        CHECK(lcd != nullptr);
        CHECK((layout.lcd.analyzer.w > 0) == (facade == 1));
        CHECK((layout.first(Kind::VuMeter) != nullptr) == (facade == 2));
        CHECK((layout.first(Kind::Dial) != nullptr) == (facade == 3));
        CHECK((layout.first(Kind::Logo) != nullptr) == (facade == 1));
        if (const Element* dial = layout.first(Kind::Dial)) {
            CHECK(dial->rect.y >= lcd->rect.y &&
                  dial->rect.y + layout.dial.needleBottom <= lcd->rect.y + lcd->rect.h);
        }
    }

    FacadeLayout layout;
    CHECK(!parseFacadeLayout("{", 1, layout, error));
    CHECK(!parseFacadeLayout(builtInLayoutJson(), 4, layout, error));
    CHECK(!parseFacadeLayout(R"({"facades":{"1":{"elements":{"x":{"type":"??"}}}}})", 1, layout,
                             error));
    CHECK(!parseFacadeLayout(R"({"facades":{"1":{"elements":{}}}})", 1, layout, error));
    CHECK(parseFacadeLayout(
        R"({"facades":{"1":{"elements":{"lcd":{"type":"lcd","rect":[-50,900,5000,10],
            "marge":24,"nom":64,"colonnes":999,"segments":20,"points":{"nom":99}}}}}})",
        1, layout, error));
    CHECK(layout.elements[0].rect.x == 0 && layout.elements[0].rect.w == 1024);
    CHECK(layout.elements[0].rect.y == 590);
    CHECK(layout.lcd.columns == 32 && layout.lcd.nameDot == 12);
    // Aucune valeur par défaut dans le code : un afficheur sans « colonnes » est refusé (EF-JSON-06)
    CHECK(!parseFacadeLayout(
        R"({"facades":{"1":{"elements":{"lcd":{"type":"lcd","rect":[0,0,10,10],"marge":24}}}}})", 1, layout,
        error));

    // Graduations du VU-mètre à intervalles égaux
    CHECK(vuFraction(-60) == 0 && vuFraction(-20) == 0 && vuFraction(3) == 1);
    CHECK(vuFraction(20) == 1);
    CHECK(std::abs(vuFraction(-10) - 1.0f / 6) < 1e-4f);
    CHECK(std::abs(vuFraction(0) - 4.0f / 6) < 1e-4f);
    CHECK(vuFraction(-3.5) > vuFraction(-5) && vuFraction(-3.5) < vuFraction(-2));

    CHECK(firstCountry(3, 2) == 0 && firstCountry(100, 0) == 0);
    CHECK(firstCountry(100, 50) == 46 && firstCountry(100, 99) == 91);
    return TEST_RESULT();
}
