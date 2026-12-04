// Boutons rotatifs au doigt : trajectoires simulées, caméra inclinée, butées,
// zone morte, seuil de départ, capture, molette ; contacts des touches et des
// popups
#include "plugins/common/gles_core/ui_settings.h"
#include "test_check.h"
#include "radio_mock_backend.h"

#include "../plugins/radio_gles/camera_projection.h"

#include "radio/surface/radio_interaction.h"
#include "radio/surface/radio_popup.h"

#include <cmath>
#include <cstdio>

using namespace radio3d;
using webradio::RadioInput;
using webradio::RadioView;
using Type = RadioInput::Type;

namespace {

struct Totals {
    int steps{0};
    int volume{0};
    int events{0};
};

Totals totals(const Inputs& inputs) {
    Totals t;
    for (const RadioInput& input : inputs) {
        if (input.type == Type::StationSteps) {
            t.steps += input.index;
            ++t.events;
        } else if (input.type == Type::VolumeDelta) {
            t.volume += input.index;
            ++t.events;
        }
    }
    return t;
}

struct Rig {
    FacadeLayout layout;
    cdp3d::Camera camera;
    CameraProjection projection{camera};
    RadioView view;

    explicit Rig(int facade, float yaw = 0, float pitch = 0) {
        std::string error;
        CHECK(parseFacadeLayout(builtInLayoutJson(), facade, layout, error));
        camera.setAngles(yaw, pitch);
        view.power = true;
        view.volume = 50;
    }
    // Position à l'écran d'un doigt à `angle` degrés (horaire depuis le haut),
    // à `distance` rayons du centre du bouton
    Point finger(const std::string& id, float angle, float distance = 0.7f) const {
        const Element* e = layout.find(id);
        const float radians = angle * 3.14159265358979f / 180.0f;
        const Point flat{e->rect.cx() + std::sin(radians) * e->radius * distance,
                         e->rect.cy() - std::cos(radians) * e->radius * distance};
        return camera.project(flat, e->height);
    }
    // Arc de `sweep` degrés (positif : horaire), puis lever du doigt
    Totals circle(const std::string& id, float from, float sweep, float step = 3,
                  float distance = 0.7f) {
        RadioInteraction touch(layout);
        Inputs out;
        touch.pointerDown(finger(id, from, distance), view, projection, out);
        const int count = static_cast<int>(std::ceil(std::abs(sweep) / step));
        for (int i = 1; i <= count; ++i) {
            touch.pointerMove(finger(id, from + sweep * i / count, distance), view, projection, out);
        }
        touch.pointerUp(finger(id, from + sweep, distance), view, projection, out);
        CHECK(!touch.pointerActive());
        return totals(out);
    }
};

void testStation() {
    for (const auto& angles : {std::pair<float, float>{0.0f, 0.0f}, {3.0f, 2.0f}, {-3.0f, -2.0f},
                               {2.0f, -2.0f}}) {
        for (const int facade : {2, 3}) {
            Rig rig(facade, angles.first, angles.second);
            // Quel que soit le point de départ, y compris autour de ±180°
            for (const float start : {0.0f, 90.0f, 170.0f, -175.0f, 275.0f}) {
                CHECK(rig.circle("station", start, 91).steps == 6);
                CHECK(rig.circle("station", start, -91).steps == -6);
            }
            CHECK(rig.circle("station", 10, 1081).steps == 72);   // trois tours
        }
    }
    Rig rig(2);
    // Changement de sens en cours de geste
    RadioInteraction touch(rig.layout);
    Inputs out;
    touch.pointerDown(rig.finger("station", 0), rig.view, rig.projection, out);
    for (float a = 3; a <= 60; a += 3) {
        touch.pointerMove(rig.finger("station", a), rig.view, rig.projection, out);
    }
    CHECK(totals(out).steps == 4);
    for (float a = 57; a >= -33; a -= 3) {   // hors d'une limite de cran
        touch.pointerMove(rig.finger("station", a), rig.view, rig.projection, out);
    }
    CHECK(totals(out).steps == -2);
    // Capture : le doigt sort du bouton, le geste continue
    for (float a = -33; a <= 61; a += 3) {
        touch.pointerMove(rig.finger("station", a, 3.0f), rig.view, rig.projection, out);
    }
    CHECK(totals(out).steps >= 3);
    // Seul le bouton tenu réagit, aucune touche enfoncée au passage
    for (const RadioInput& input : out) {
        CHECK(input.type == Type::StationSteps);
    }
    touch.pointerUp({0, 0}, rig.view, rig.projection, out);

    // Seuil de départ de 4°, et un simple contact ne fait rien
    CHECK(rig.circle("station", 0, 0).events == 0);
    CHECK(rig.circle("station", 0, 3.5f, 1).events == 0);
    // Rotation 1:1 : le seuil franchi, les premiers degrés comptent
    CHECK(rig.circle("station", 0, 15.2f, 1).steps == 1);
    CHECK(rig.circle("station", 0, 14.0f, 1).steps == 0);

    // Zone morte : près du centre, rien ne tourne ; la reprise est sans à-coup
    CHECK(rig.circle("station", 0, 180, 3, 0.2f).events == 0);
    RadioInteraction through(rig.layout);
    Inputs crossed;
    through.pointerDown(rig.finger("station", 0), rig.view, rig.projection, crossed);
    through.pointerMove(rig.finger("station", 0, 0.1f), rig.view, rig.projection, crossed);
    through.pointerMove(rig.finger("station", 180, 0.7f), rig.view, rig.projection, crossed);
    CHECK(totals(crossed).events == 0);
    for (float a = 183; a <= 211; a += 3) {
        through.pointerMove(rig.finger("station", a), rig.view, rig.projection, crossed);
    }
    CHECK(totals(crossed).steps == 1);
}

void testVolume() {
    for (const int facade : {1, 2, 3}) {
        Rig rig(facade, 3, -2);
        // 270° pour 0 à 100
        CHECK(std::abs(rig.circle("volume", -40, 135).volume - 50) <= 1);
        CHECK(std::abs(rig.circle("volume", 0, -67.5f).volume + 25) <= 1);
        // Butées
        CHECK(rig.circle("volume", 0, 700).volume == 50);
        CHECK(rig.circle("volume", 0, -700).volume == -50);
        // Au-delà de la butée, revenir en arrière agit aussitôt
        RadioInteraction touch(rig.layout);
        Inputs out;
        touch.pointerDown(rig.finger("volume", 0), rig.view, rig.projection, out);
        for (float a = 5; a <= 400; a += 5) {
            touch.pointerMove(rig.finger("volume", a), rig.view, rig.projection, out);
        }
        CHECK(totals(out).volume == 50);
        for (float a = 395; a >= 373; a -= 2) {
            touch.pointerMove(rig.finger("volume", a), rig.view, rig.projection, out);
        }
        CHECK(totals(out).volume < 42 && totals(out).volume > 37);
        touch.pointerUp({0, 0}, rig.view, rig.projection, out);
    }
    Rig standby(3);
    standby.view.power = false;
    CHECK(standby.circle("volume", 0, 180).events == 0);
}

void testContacts() {
    for (const int facade : {1, 2, 3}) {
        Rig rig(facade, 3, 2);
        for (const Element* control : rig.layout.controls()) {
            const float top = control->kind == Kind::PresetKey ? 7.0f
                              : control->kind == Kind::Knob ? control->height
                                                            : 12.0f;
            const Point at = rig.camera.project(control->center(), top);
            RadioInteraction touch(rig.layout);
            CHECK(touch.hitTest(at, rig.view, rig.projection) == control->command);
            if (control->kind != Kind::Knob) {
                Inputs out;
                touch.pointerDown(at, rig.view, rig.projection, out);
                touch.pointerDown(at, rig.view, rig.projection, out);   // second doigt
                touch.pointerUp(at, rig.view, rig.projection, out);
                CHECK(out.size() == 2 && out[0].type == Type::PointerDown &&
                      out[1].type == Type::PointerUp && out[0].text == control->command);
                out.clear();
                touch.pointerDown(at, rig.view, rig.projection, out);
                touch.pointerMove({-100, -100}, rig.view, rig.projection, out);
                touch.pointerUp({-100, -100}, rig.view, rig.projection, out);
                CHECK(out.size() == 2 && out[1].type == Type::PointerCancel);
            }
        }
        CHECK(RadioInteraction(rig.layout).hitTest({512, 10}, rig.view, rig.projection).empty());
    }

    // Molette
    Rig rig(2);
    RadioInteraction touch(rig.layout);
    Inputs out;
    touch.wheel(rig.finger("station", 40), -1, rig.view, rig.projection, out);
    CHECK(out.back().type == Type::StationSteps && out.back().index == 1);
    touch.wheel(rig.finger("station", 40), 1, rig.view, rig.projection, out);
    CHECK(out.back().index == -1);
    touch.wheel(rig.finger("volume", 0), -1, rig.view, rig.projection, out);
    CHECK(out.back().type == Type::VolumeDelta && out.back().index == 2);
    touch.wheel({400, 150}, 1, rig.view, rig.projection, out);
    CHECK(out.back().type == Type::VolumeDelta && out.back().index == -2);

    // Popup des pays : clic, glisser et molette
    rig.view.countries.visible = true;
    rig.view.countries.selected = 20;
    rig.view.countries.items.resize(60);
    const auto at = [&](const Rect& r) {
        return rig.camera.project({r.cx(), r.cy()}, cdp3d::sceneConstants().popupZ);
    };
    out.clear();
    touch.wheel(at(countryLine(0)), 1, rig.view, rig.projection, out);
    CHECK(out.back().type == Type::ListScroll && out.back().index == 1);
    out.clear();
    touch.pointerDown(at(countryLine(2)), rig.view, rig.projection, out);
    touch.pointerUp(at(countryLine(2)), rig.view, rig.projection, out);
    CHECK(out.size() == 1 && out[0].type == Type::ListSelect && out[0].index == 18);
    out.clear();
    const Point start = at(countryLine(6));
    touch.pointerDown(start, rig.view, rig.projection, out);
    touch.pointerMove({start.x, start.y - 100}, rig.view, rig.projection, out);
    touch.pointerUp({start.x, start.y - 100}, rig.view, rig.projection, out);
    CHECK(out.size() == 1 && out[0].type == Type::ListScroll && out[0].index == 2);

    rig.view.countries.visible = false;
    rig.view.decoder.visible = true;
    out.clear();
    touch.pointerDown(at(kDecoderOk), rig.view, rig.projection, out);
    touch.pointerUp(at(kDecoderOk), rig.view, rig.projection, out);
    CHECK(out.size() == 2 && out[0].text == "ok");
    out.clear();
    touch.wheel(at(kDecoderOk), 1, rig.view, rig.projection, out);
    CHECK(out.empty());
}

} // namespace

int main() {
    testStation();
    testVolume();
    testContacts();
    return TEST_RESULT();
}
