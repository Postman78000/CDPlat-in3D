// Façade 2D du lecteur de CD (issue #34) : composée à partir des images exportées par export_2d en
// 1024x600. Vérifie l'état de repos, la mise sous tension, les zones redessinées (une touche, le
// volume, une ligne de texte, une colonne du spectre), les fenêtres, et que la composition par
// morceaux redonne exactement une composition complète.
// Exigences couvertes : #34 (points 3, 7 et 8)
#include "test_check.h"

#include "asset_set.h"
#include "canvas.h"
#include "cd_view.h"
#include "core/interaction.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

using namespace fb2d;

namespace {

bool sameImage(const Image& a, const Image& b) {
    return a.width == b.width && a.height == b.height && a.rgba == b.rgba;
}

bool sameInside(const Image& a, const Image& b, const IRect& r) {
    for (int y = r.y; y < r.bottom(); ++y) {
        for (int x = r.x; x < r.right(); ++x) {
            for (int c = 0; c < 4; ++c) {
                if (a.at(x, y)[c] != b.at(x, y)[c]) {
                    return false;
                }
            }
        }
    }
    return true;
}

cdp3d::ViewState poweredView(const cdp3d::SceneLayout& layout) {
    cdp3d::ViewState view;
    view.power = true;
    view.lcdEnabled = true;
    view.eqEnabled = true;
    view.volumeEnabled = true;
    view.volume = 50;
    for (const cdp3d::ButtonLayout& b : layout.buttons) {
        view.buttons[b.name] = {false, true, false};
    }
    return view;
}

} // namespace

int main() {
    AssetSet assets;
    std::string error;
    if (!assets.load(CDP_TEST_ASSETS, error)) {
        std::printf("images exportées absentes (%s) : essai ignoré\n", error.c_str());
        return 77;
    }
    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    cdp3d::SceneLayout layout;
    cdp3d::Scene3dConfig config;
    CHECK(cdp3d::parseSceneResources(text.str(), layout, config, error));

    CdView view;
    CHECK(view.load(assets, layout, config.equalizerDecayMs, error));
    Canvas canvas;
    canvas.resize(assets.width(), assets.height());
    const std::vector<int> silence(16, 0);

    // Repos : la façade éteinte, telle quelle
    cdp3d::ViewState state;
    IRect dirty = view.update(canvas, state, "", silence, 0);
    CHECK(dirty == canvas.bounds());
    const Image background = *assets.image("fond.png");
    CHECK(sameImage(canvas.image(), background));
    // Rien n'a changé : rien à présenter
    CHECK(view.update(canvas, state, "", silence, 10).empty());

    // Mise sous tension : tout est redessiné, l'afficheur allumé et vide apparaît
    state = poweredView(layout);
    dirty = view.update(canvas, state, "", silence, 20);
    CHECK(dirty == canvas.bounds());
    CHECK(!sameImage(canvas.image(), background));
    const IRect lcd = {342, 185, 552, 202};
    CHECK(!sameInside(canvas.image(), background, lcd));
    // Ce qui est hors des touches et de l'afficheur ne bouge pas
    CHECK(sameInside(canvas.image(), background, {0, 0, 1024, 30}));

    // Une touche allumée : seule sa zone est redessinée
    state.buttons["play"] = {true, true, false};
    const Image before = canvas.image();
    dirty = view.update(canvas, state, "", silence, 30);
    CHECK(dirty == view.buttonRect("play"));
    CHECK(!sameInside(canvas.image(), before, view.buttonRect("play")));

    // Une touche enfoncée, puis relâchée
    dirty = view.update(canvas, state, "stop", silence, 40);
    CHECK(dirty == view.buttonRect("stop"));
    dirty = view.update(canvas, state, "", silence, 50);
    CHECK(dirty == view.buttonRect("stop"));

    // Volume : seule la poignée change
    state.volume = 90;
    dirty = view.update(canvas, state, "", silence, 60);
    CHECK(!dirty.empty());
    CHECK(dirty.w < 100 && dirty.h < 120);

    // Texte : seule la ligne touchée est redessinée
    state.lcdTop = "CD";
    dirty = view.update(canvas, state, "", silence, 70);
    CHECK(!dirty.empty() && dirty.h < 60);
    const Image withText = canvas.image();
    state.lcdMessage = true;   // message fixe : pas de défilement, résultat reproductible
    state.lcdBottom = "Piste 3";
    dirty = view.update(canvas, state, "", silence, 80);
    CHECK(!dirty.empty());
    CHECK(!sameImage(canvas.image(), withText));

    // Spectre : une colonne qui monte ne touche que cette colonne
    std::vector<int> levels(16, 0);
    levels[3] = 5;
    dirty = view.update(canvas, state, "", levels, 90);
    CHECK(!dirty.empty() && dirty.w < 40);

    // Tout le spectre (pour regarder le résultat)
    for (int i = 0; i < 16; ++i) {
        levels[static_cast<size_t>(i)] = 1 + (i * 5) % 9;
    }
    CHECK(!view.update(canvas, state, "", levels, 95).empty());

    // Fenêtre Bluetooth : image entière ; elle se ferme en revenant à la façade
    cdp3d::ViewState popup = state;
    popup.btVisible = true;
    dirty = view.update(canvas, popup, "", levels, 100);
    CHECK(dirty == canvas.bounds());
    CHECK(!sameImage(canvas.image(), withText));
    dirty = view.update(canvas, state, "", levels, 110);
    CHECK(dirty == canvas.bounds());

    // Texte des fenêtres : liste des appareils, chiffres du code, télécommande. Seule la fenêtre est redessinée
    popup.btItems = {{"Enceinte", false}, {"Casque", true}};
    popup.btSelected = 0;
    view.update(canvas, popup, "", levels, 111);
    const Image listed = canvas.image();
    popup.btSelected = 1;
    dirty = view.update(canvas, popup, "", levels, 112);
    CHECK(!dirty.empty() && dirty.w < canvas.width() && dirty.h < canvas.height());
    CHECK(!sameImage(canvas.image(), listed));
    CHECK(view.update(canvas, popup, "", levels, 113).empty());
    cdp3d::ViewState code = state;
    code.pinVisible = true;
    view.update(canvas, code, "", levels, 114);
    const Image blank = canvas.image();
    code.pinDigits = "12";
    CHECK(!view.update(canvas, code, "", levels, 115).empty());
    CHECK(!sameImage(canvas.image(), blank));
    cdp3d::ViewState learn = state;
    learn.irVisible = true;
    view.update(canvas, learn, "", levels, 116);
    const Image asked = canvas.image();
    learn.irQuestion = "PRESS PLAY";
    CHECK(view.needsFrame(learn));
    CHECK(!view.update(canvas, learn, "", levels, 117).empty());
    CHECK(!sameImage(canvas.image(), asked));
    view.update(canvas, state, "", levels, 118);

    // La composition par morceaux est exactement la composition complète
    Canvas fresh;
    fresh.resize(assets.width(), assets.height());
    CdView other;
    CHECK(other.load(assets, layout, config.equalizerDecayMs, error));
    other.update(fresh, state, "", levels, 110);
    CHECK(sameImage(canvas.image(), fresh.image()));

    // Entrée : un contact sur une touche de l'image produit la commande de cette touche, comme en 3D
    // (mêmes zones, caméra au repos, une scène 1024x600 affichée à l'échelle 1)
    {
        cdp3d::Interaction interaction(layout, config);
        const cdp3d::Camera camera(config.camera, config.format);
        const cdp3d::ViewState on = poweredView(layout);
        for (const char* name : {"play", "stop", "eject", "power"}) {
            const IRect r = view.buttonRect(name);
            const cdp3d::Point at{static_cast<float>(r.x + r.w / 2), static_cast<float>(r.y + r.h / 2)};
            CHECK(interaction.hitTest(at, on, camera) == name);
            std::vector<cdpui::UiInput> out;
            interaction.pointerDown(at, on, camera, out);
            CHECK(interaction.pressed() == name);
            interaction.pointerUp(at, on, camera, out);
            CHECK(!out.empty());
            CHECK(interaction.pressed().empty());
        }
        // Hors de toute touche : rien
        CHECK(interaction.hitTest({600, 120}, on, camera).empty());
    }

    // Pour regarder le résultat : FB2D_DUMP=<fichier.png>
    if (const char* dump = std::getenv("FB2D_DUMP")) {
        stbi_write_png(dump, canvas.width(), canvas.height(), 4, canvas.image().rgba.data(), canvas.width() * 4);
    }
    return TEST_RESULT();
}
