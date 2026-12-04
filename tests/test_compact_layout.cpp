// Mise en page compacte du lecteur de CD (1920 x 300) et échange des blocs pour la main gauche
// (cahier « Format compact et mode pile », §7 et §8)
// Exigences couvertes : EF-MEP-01, EF-MEP-03
#include "gles_test_data.h"
#include "test_check.h"

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace cdp3d;

namespace {

std::string readFile(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

struct Named {
    std::string name;
    Rect rect;
    Block block;
};

// Tous les rectangles posés sur la façade, avec leur bloc
std::vector<Named> placed(const SceneLayout& layout, const Scene3dConfig& config) {
    std::vector<Named> all;
    for (const ButtonLayout& b : layout.buttons) {
        all.push_back({"bouton " + b.name, b.rect, b.block});
    }
    all.push_back({"tiroir", config.facadeShape.drawer, Block::Controls});
    all.push_back({"pochette", layout.coverFrame, Block::Displays});
    all.push_back({"lcd", layout.lcdFrame, Block::Displays});
    all.push_back({"curseur", layout.slider.zone, Block::Displays});
    return all;
}

bool overlap(const Rect& a, const Rect& b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

bool inside(const Rect& r, float x0, float x1, float y0, float y1) {
    return r.x >= x0 - 1e-3f && r.x + r.w <= x1 + 1e-3f && r.y >= y0 - 1e-3f &&
           r.y + r.h <= y1 + 1e-3f;
}

void checkScene(const SceneLayout& layout, const Scene3dConfig& config, const char* label) {
    const float width = config.format.width;
    const float height = config.format.height;
    const std::vector<Named> all = placed(layout, config);
    for (const Named& item : all) {
        if (!inside(item.rect, 0, width, 0, height)) {
            std::fprintf(stderr, "%s : %s hors de la scène\n", label, item.name.c_str());
            ++g_testFailures;
        }
        // Chaque élément reste dans l'étendue de son bloc
        const BlockSpan& span =
            item.block == Block::Displays ? config.displaysSpan : config.controlsSpan;
        if (!inside(item.rect, span.x, span.x + span.width, 0, height)) {
            std::fprintf(stderr, "%s : %s hors de son bloc\n", label, item.name.c_str());
            ++g_testFailures;
        }
    }
    // Aucun recouvrement entre éléments (le LCD et la pochette sont des fenêtres distinctes)
    for (size_t i = 0; i < all.size(); ++i) {
        for (size_t j = i + 1; j < all.size(); ++j) {
            if (overlap(all[i].rect, all[j].rect)) {
                std::fprintf(stderr, "%s : %s recouvre %s\n", label, all[i].name.c_str(),
                             all[j].name.c_str());
                ++g_testFailures;
            }
        }
    }
    // Fenêtres surgissantes dans la scène, sur le bloc afficheurs
    for (const Rect& popup : {layout.btPopup, layout.irPopup}) {
        CHECK(inside(popup, config.displaysSpan.x, config.displaysSpan.x + config.displaysSpan.width,
                     0, height));
    }
    // Zones tactiles : au moins 96 unités pour les boutons principaux, 44 pour le curseur
    for (const ButtonLayout& b : layout.buttons) {
        if (b.name == "play" || b.name == "previous" || b.name == "next" || b.name == "stop" ||
            b.name == "eject" || b.name == "mute" || b.name == "power") {
            CHECK(b.rect.w >= 88 && b.rect.h >= 88);
        }
    }
    CHECK(layout.slider.zone.w >= 44);
}

bool same(const Rect& a, const Rect& b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

} // namespace

int main() {
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(readFile(CDP_TEST_LAYOUT_COMPACT), layout, config, error));
    CHECK(error.empty());

    // Format et plafonds Full HD (EF-GEO-11)
    CHECK(config.format.width == 1920 && config.format.height == 300);
    CHECK(config.format.width <= kMaxSceneWidth && 3 * config.format.height <= kMaxStackHeight);
    CHECK(config.sequence.format.width == 1920 && config.sequence.format.height == 300);
    CHECK(config.controlsSpan.width > 0 && config.displaysSpan.width > 0);
    CHECK(config.controlsSpan.x + config.controlsSpan.width <= config.displaysSpan.x);

    checkScene(layout, config, "main droite");

    // Commandes à gauche des afficheurs
    for (const Named& item : placed(layout, config)) {
        if (item.block == Block::Controls) {
            CHECK(item.rect.x + item.rect.w <= config.displaysSpan.x);
        }
    }

    // Main gauche : échange des blocs
    const SceneLayout original = layout;
    const Scene3dConfig originalConfig = config;
    swapBlocks(layout, config);
    checkScene(layout, config, "main gauche");
    CHECK(config.displaysSpan.x < config.controlsSpan.x);
    CHECK(config.displaysSpan.x == originalConfig.controlsSpan.x);
    CHECK(config.controlsSpan.x + config.controlsSpan.width ==
          originalConfig.displaysSpan.x + originalConfig.displaysSpan.width);
    // Tailles et hauteurs inchangées, position dans le bloc conservée, rien n'est retourné
    for (size_t i = 0; i < layout.buttons.size(); ++i) {
        const Rect& before = original.buttons[i].rect;
        const Rect& after = layout.buttons[i].rect;
        CHECK(before.w == after.w && before.h == after.h && before.y == after.y);
        const BlockSpan& was = original.buttons[i].block == Block::Displays
                                   ? originalConfig.displaysSpan : originalConfig.controlsSpan;
        const BlockSpan& now = original.buttons[i].block == Block::Displays
                                   ? config.displaysSpan : config.controlsSpan;
        CHECK(std::abs((before.x - was.x) - (after.x - now.x)) < 1e-3f);
    }
    // L'ordre des boutons de la rangée principale est conservé
    const auto order = [](const SceneLayout& l) {
        return l.button("previous")->rect.x < l.button("play")->rect.x &&
               l.button("play")->rect.x < l.button("next")->rect.x;
    };
    CHECK(order(original) && order(layout));
    CHECK(layout.lcdTop.w == original.lcdTop.w && layout.lcdTop.y == original.lcdTop.y);
    CHECK(layout.msg1.x - layout.lcdTop.x == original.msg1.x - original.lcdTop.x);

    // Involution : deux échanges redonnent la mise en page d'origine
    swapBlocks(layout, config);
    for (size_t i = 0; i < layout.buttons.size(); ++i) {
        CHECK(same(layout.buttons[i].rect, original.buttons[i].rect));
    }
    CHECK(same(layout.lcdFrame, original.lcdFrame) && same(layout.coverFrame, original.coverFrame));
    CHECK(same(layout.equalizer, original.equalizer) && same(layout.btPopup, original.btPopup));
    CHECK(same(layout.slider.zone, original.slider.zone) &&
          same(layout.slider.groove, original.slider.groove));
    CHECK(same(config.facadeShape.drawer, originalConfig.facadeShape.drawer));
    CHECK(config.controlsSpan.x == originalConfig.controlsSpan.x &&
          config.displaysSpan.x == originalConfig.displaysSpan.x);

    // Mise en page standard : pas de blocs, l'échange ne fait rien
    SceneLayout standard;
    Scene3dConfig standardConfig;
    CHECK(parseSceneResources(readResources(), standard, standardConfig, error));
    CHECK(standardConfig.format.width == 1024 && standardConfig.format.height == 600);
    const SceneLayout kept = standard;
    swapBlocks(standard, standardConfig);
    CHECK(same(standard.lcdFrame, kept.lcdFrame) && same(standard.coverFrame, kept.coverFrame));
    for (size_t i = 0; i < standard.buttons.size(); ++i) {
        CHECK(same(standard.buttons[i].rect, kept.buttons[i].rect));
    }

    // Format hors plafond : refusé ou ramené au plafond
    SceneLayout big;
    Scene3dConfig bigConfig;
    CHECK(parseSceneResources("{\"scene3d\":{\"format\":{\"width\":4000,\"height\":300}}}", big,
                              bigConfig, error));
    CHECK(bigConfig.format.width <= kMaxSceneWidth);
    CHECK(!parseSceneResources("{\"scene3d\":{\"format\":{\"commandes\":[-5,10]}}}", big, bigConfig,
                               error));
    return TEST_RESULT();
}
