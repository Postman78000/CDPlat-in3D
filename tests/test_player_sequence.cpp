// Séquence de mise sous tension : états, rotations, boîtier, cadrage et CD
#include "test_check.h"

#include "../plugins/player_champagne_gles/core/cd_tray.h"
#include "../plugins/player_champagne_gles/core/facade.h"
#include "../plugins/common/gles_core/camera.h"
#include "../plugins/common/gles_core/player_sequence.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

using namespace cdp3d;

namespace {

bool near(float a, float b, float tolerance = 1e-3f) { return std::abs(a - b) <= tolerance; }

Point toScreen(const Camera& camera, const glm::vec3& p) {
    const Point at = camera.project({p.x, kSceneHeight - p.y}, p.z);
    return {at.x, kSceneHeight - at.y};      // y vers le haut, comme ViewRect
}

void testStates(const SequenceConfig& cfg) {
    PlayerSequence sequence;
    sequence.configure(cfg, true);
    sequence.update(false, true, 0);
    CHECK(sequence.state() == SequenceState::Idle && !sequence.active());
    sequence.update(true, true, 1000);
    CHECK(sequence.state() == SequenceState::Recoil && sequence.holding());
    CHECK(sequence.recoil(1000) == 0.0f && near(sequence.recoil(1500), 0.5f));

    // Les phases s'enchaînent dans l'ordre, à leurs échéances exactes
    const double t0 = 1000;
    const double openAt = t0 + cfg.recoilMs, dropAt = openAt + cfg.openMs,
                 closeAt = dropAt + cfg.discMs, returnAt = closeAt + cfg.closeMs,
                 idleAt = returnAt + cfg.returnMs;
    struct Step {
        double at;
        SequenceState state;
    };
    for (const Step& step : {Step{openAt + 1, SequenceState::Opening},
                             Step{dropAt + 1, SequenceState::DiscDrop},
                             Step{closeAt + 1, SequenceState::Closing},
                             Step{returnAt + 1, SequenceState::Return},
                             Step{idleAt + 1, SequenceState::Idle}}) {
        sequence.update(true, true, step.at);
        CHECK(sequence.state() == step.state);
        if (sequence.state() != step.state) {
            std::fprintf(stderr, "  obtenu : %s\n", sequenceStateName(sequence.state()));
        }
    }
    CHECK(sequence.recoil(idleAt + 1) == 0.0f && sequence.tray(idleAt + 1).slide == 0.0f);
    CHECK(!sequence.active() && !sequence.holding());

    // Au milieu de chaque phase : adoucissement et pièces à leur place
    PlayerSequence mid;
    mid.configure(cfg, true);
    mid.update(false, true, 0);
    mid.update(true, true, 0);
    mid.update(true, true, cfg.recoilMs + cfg.openMs / 2);
    const double halfOpen = cfg.recoilMs + cfg.openMs / 2;
    CHECK(mid.recoil(halfOpen) == 1.0f && near(mid.tray(halfOpen).slide, 0.5f));
    CHECK(!mid.tray(halfOpen).discVisible);
    const double halfDrop = cfg.recoilMs + cfg.openMs + cfg.discMs / 2;
    mid.update(true, true, halfDrop);
    CHECK(mid.tray(halfDrop).slide == 1.0f && near(mid.tray(halfDrop).discLanding, 0.5f));
    const double halfClose = cfg.recoilMs + cfg.openMs + cfg.discMs + cfg.closeMs / 2;
    mid.update(true, true, halfClose);
    CHECK(near(mid.tray(halfClose).slide, 0.5f) && mid.tray(halfClose).discLanding == 1.0f);
    CHECK(mid.tray(halfClose).discVisible && mid.recoil(halfClose) == 1.0f);

    // Un seul grand pas : même résultat que des petits
    PlayerSequence jump;
    jump.configure(cfg, true);
    jump.update(false, true, 0);
    jump.update(true, true, 0);
    jump.update(true, true, 60000);
    CHECK(jump.state() == SequenceState::Idle);

    // Pochette en retard : le tiroir attend, puis le disque est imprimé
    PlayerSequence late;
    late.configure(cfg, true);
    late.update(false, true, 0, false);
    late.update(true, true, 0, false);
    const double ready = cfg.recoilMs + cfg.openMs;
    late.update(true, true, ready + 700, false);
    CHECK(late.state() == SequenceState::Opening && late.tray(ready + 700).slide == 1.0f);
    CHECK(!late.tray(ready + 700).discVisible && late.active());
    late.update(true, true, ready + 900, true);
    CHECK(late.state() == SequenceState::DiscDrop && late.tray(ready + 900).discPrinted);

    // Pochette absente : disque nu après l'attente maximale
    PlayerSequence none;
    none.configure(cfg, true);
    none.update(false, true, 0, false);
    none.update(true, true, 0, false);
    none.update(true, true, ready + cfg.coverWaitMs - 1, false);
    CHECK(none.state() == SequenceState::Opening);
    none.update(true, true, ready + cfg.coverWaitMs + 1, false);
    CHECK(none.state() == SequenceState::DiscDrop);
    none.update(true, true, ready + cfg.coverWaitMs + 100, true);
    CHECK(none.tray(ready + cfg.coverWaitMs + 100).discVisible &&
          !none.tray(ready + cfg.coverWaitMs + 100).discPrinted);

    // Extinction à tout moment : pas de saut, retour de face jusqu'à Idle
    for (const double cutAt : {200.0, 1300.0, 2200.0, 3000.0, 3900.0}) {
        PlayerSequence cut;
        cut.configure(cfg, true);
        cut.update(false, true, 0);
        cut.update(true, true, 0);
        cut.update(true, true, cutAt - 1);
        const float recoil = cut.recoil(cutAt);
        const float slide = cut.tray(cutAt).slide;
        cut.update(false, true, cutAt);
        CHECK(near(cut.recoil(cutAt), recoil) && near(cut.tray(cutAt).slide, slide));
        CHECK(!cut.holding());
        if (cutAt < cfg.recoilMs + cfg.openMs + cfg.discMs) {
            CHECK(!cut.tray(cutAt).discVisible);   // pas de disque en l'air
        }
        cut.update(false, true, cutAt + 5000);
        CHECK(cut.state() == SequenceState::Idle && cut.recoil(cutAt + 5000) == 0.0f);
    }

    // Rallumage pendant le retour : repart de la position atteinte
    PlayerSequence again;
    again.configure(cfg, true);
    again.update(false, true, 0);
    again.update(true, true, 0);
    again.update(false, true, 500);
    const float reached = again.recoil(700);
    again.update(true, true, 700);
    CHECK(again.state() == SequenceState::Recoil && near(again.recoil(700), reached));

    // Mouvements réduits, ou tiroir désactivé : aucune animation
    PlayerSequence still;
    still.configure(cfg, true);
    still.update(false, false, 0);
    still.update(true, false, 10);
    CHECK(!still.active() && still.recoil(500) == 0.0f);
    PlayerSequence disabled;
    disabled.configure(cfg, false);
    disabled.update(false, true, 0);
    disabled.update(true, true, 10);
    CHECK(!disabled.active());
}

} // namespace

int main() {
    std::ifstream in(CDP_TEST_LAYOUT, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    SceneLayout layout;
    Scene3dConfig config;
    std::string error;
    CHECK(parseSceneResources(content.str(), layout, config, error));
    const SequenceConfig& cfg = config.sequence;
    const Camera camera(config.camera);

    // Valeurs demandées
    CHECK(cfg.recoilMs == 1000 && cfg.openMs == 800 && cfg.discMs == 800 &&
          cfg.closeMs == 800 && cfg.returnMs == 1000);
    CHECK(near(playerDepth(cfg), 0.8f * kSceneWidth));
    // Android : épaisseur de smartphone, proportionnelle au grand côté de chaque façade
    SequenceConfig phone = cfg;
    phone.format = kPortraitFormat;
    CHECK(near(playerDepth(phoneBody(phone)), 0.05f * kPortraitFormat.height));
    phone.format = kWideFormat;
    CHECK(near(playerDepth(phoneBody(phone)), 0.05f * kWideFormat.width));
    CHECK(cfg.yawDeg == -45 && cfg.pitchDeg == 30);

    testStates(cfg);

    // Rotations : la façade se tourne vers la gauche, le dessus vers l'utilisateur,
    // et le flanc droit devient visible
    const glm::mat4 rotation = playerRotation(cfg, 1.0f);
    const glm::vec3 front(rotation * glm::vec4(0, 0, 1, 0));
    const glm::vec3 top(rotation * glm::vec4(0, 1, 0, 0));
    const glm::vec3 right(rotation * glm::vec4(1, 0, 0, 0));
    CHECK(front.x < -0.5f && front.z > 0.3f);
    CHECK(near(top.y, std::cos(3.14159265f / 6)) && near(top.z, std::sin(3.14159265f / 6)));
    CHECK(right.z > 0.3f);
    // Ordre T x Rx x Ry
    const float yaw = 3.14159265f / 4, pitch = 3.14159265f / 6;   // 45 et 30 degres
    const glm::vec3 afterY(std::cos(-yaw), 0.0f, -std::sin(-yaw));
    const glm::vec3 expected(afterY.x, -afterY.z * std::sin(pitch), afterY.z * std::cos(pitch));
    CHECK(glm::length(right - expected) < 1e-4f);
    // Au repos : identité exacte ; la rotation se fait autour du centre
    CHECK(playerModel(cfg, 0.0f, {}) == glm::mat4(1));
    const glm::vec3 target(500.0f, 250.0f, -2000.0f);
    const glm::vec3 moved(playerModel(cfg, 1.0f, target) * glm::vec4(playerCenter(cfg), 1));
    CHECK(glm::length(moved - target) < 0.01f);

    // Tiroir et boîtier
    const FacadeMeshes facade = buildFacade(layout, config, 8);
    CHECK(facade.hasDrawer);
    const Opening opening = facade.openings.back();
    const CdTrayMeshes tray = buildCdTray(config.tray, opening, 8);
    std::vector<glm::vec3> trayOpen;
    const glm::mat4 openNode = cdTrayNode(config.tray, opening, CdTrayPose{1.0f});
    for (const MeshData* mesh : {&tray.face, &tray.faceEdge, &tray.body, &tray.recess}) {
        for (const Vertex& v : mesh->vertices) {
            trayOpen.push_back(glm::vec3(openNode * glm::vec4(v.position, 1.0f)));
        }
    }
    const std::vector<glm::vec3> points =
        playerBoundingPoints(cfg, config.buttonShape.height, trayOpen);

    // Cadrage : tout tient dans la fenêtre avec la marge, quel que soit son
    // format, et au moins un point touche la limite (recul non excessif)
    struct Window {
        int w, h;
    };
    for (const Window& window : {Window{1024, 600}, Window{1920, 1080}, Window{800, 800},
                                 Window{600, 1000}, Window{2560, 1080}, Window{3840, 2160}}) {
        const float scale = std::min(window.w / kSceneWidth, window.h / kSceneHeight);
        const ViewRect view = visibleRect(scale, (window.w - kSceneWidth * scale) / 2,
                                          (window.h - kSceneHeight * scale) / 2, window.w,
                                          window.h);
        CHECK(near((view.right - view.left) / (view.top - view.bottom),
                   static_cast<float>(window.w) / window.h));
        const glm::vec3 framed = framedCenter(cfg, points, camera.eye(), view);
        const glm::mat4 model = playerModel(cfg, 1.0f, framed);
        const float cx = (view.left + view.right) / 2, cy = (view.bottom + view.top) / 2;
        const float halfW = (view.right - view.left) / 2, halfH = (view.top - view.bottom) / 2;
        float widest = 0;
        for (const glm::vec3& point : points) {
            const Point at = toScreen(camera, glm::vec3(model * glm::vec4(point, 1.0f)));
            widest = std::max({widest, std::abs(at.x - cx) / halfW,
                               std::abs(at.y - cy) / halfH});
        }
        std::printf("%4dx%-4d recul %.0f unites, occupation %.3f\n", window.w, window.h,
                    -framed.z + playerCenter(cfg).z, widest);
        CHECK(widest <= 1.0f - cfg.fitMargin + 0.002f);
        CHECK(widest >= 1.0f - cfg.fitMargin - 0.002f);
        CHECK(framed.z < playerCenter(cfg).z);   // le lecteur recule
    }

    // Fermé, le tiroir tient dans le boîtier ; il ne sort que par l'ouverture et
    // reste à l'horizontale
    int outside = 0, tilted = 0;
    for (const float slide : {0.0f, 0.25f, 0.5f, 1.0f}) {
        const glm::mat4 node = cdTrayNode(config.tray, opening, CdTrayPose{slide});
        tilted += !(near(node[1].y, 1.0f) && near(node[2].z, 1.0f));
        for (const MeshData* mesh : {&tray.face, &tray.faceEdge, &tray.body, &tray.recess}) {
            for (const Vertex& v : mesh->vertices) {
                const glm::vec3 p(node * glm::vec4(v.position, 1.0f));
                outside += std::abs(p.x - opening.center.x) >
                               opening.width / 2 + opening.chamfer + 0.01f ||
                           std::abs(p.y - opening.center.y) >
                               opening.height / 2 + opening.chamfer + 0.01f ||
                           (slide == 0.0f && p.z < -playerDepth(cfg));
            }
        }
    }
    CHECK(outside == 0);
    CHECK(tilted == 0);

    // CD : descente verticale, d'abord hors de l'image, jamais sous le logement,
    // puis solidaire du tiroir
    const MeshData cd = buildCdDisc(config.tray, opening);
    const CdTrayDimensions size = cdTrayDimensions(config.tray, opening);
    const float floorY = config.tray.plateTop - config.tray.wellDepth;
    const ViewRect base;
    const glm::mat4 player =
        playerModel(cfg, 1.0f, framedCenter(cfg, points, camera.eye(), base));
    const glm::mat4 toTray = glm::inverse(openNode);
    int visibleAtStart = 0, sunk = 0, wandered = 0;
    for (int step = 0; step <= 100; ++step) {
        const CdTrayPose flying{1.0f, static_cast<float>(step) / 100, true};
        const glm::mat4 model =
            cdTrayDiscModel(config.tray, cfg, opening, flying);
        const glm::vec3 center(toTray * model * glm::vec4(0, 0, 0, 1));
        wandered += !near(center.x, 0.0f, 0.01f) || !near(center.z, size.discCenterZ, 0.01f);
        for (const Vertex& v : cd.vertices) {
            const glm::vec3 world(model * glm::vec4(v.position, 1.0f));
            sunk += glm::vec3(toTray * glm::vec4(world, 1.0f)).y < floorY - 0.01f;
            if (step == 0) {
                const Point at =
                    toScreen(camera, glm::vec3(player * glm::vec4(world, 1.0f)));
                visibleAtStart += at.x > base.left && at.x < base.right &&
                                  at.y > base.bottom && at.y < base.top;
            }
        }
    }
    CHECK(wandered == 0);
    CHECK(sunk == 0);
    std::printf("CD au depart : %d sommets sur %zu dans l'image\n", visibleAtStart,
                cd.vertices.size());
    CHECK(visibleAtStart == 0);
    const CdTrayPose closing{0.4f, 1.0f, true};
    const glm::mat4 attached = cdTrayNode(config.tray, opening, closing) *
                               cdTrayDiscAnchor(config.tray, opening);
    const glm::mat4 disc = cdTrayDiscModel(config.tray, cfg, opening, closing);
    float drift = 0;
    for (int i = 0; i < 4; ++i) {
        drift = std::max(drift, glm::length(attached[i] - disc[i]));
    }
    CHECK(drift < 1e-3f);

    // Boîtier : parois et fond, normales unitaires tournées vers l'extérieur
    const MeshData body = buildPlayerBody(config.facadeShape.cornerRadius,
                                          config.facadeShape.thickness, playerDepth(cfg), 8);
    int badNormals = 0, inward = 0;
    float back = 0, left = 1e9f, rightEdge = -1e9f;
    for (const Vertex& v : body.vertices) {
        badNormals += !near(glm::length(v.normal), 1.0f);
        const glm::vec3 outwards = v.position - playerCenter(cfg);
        inward += glm::dot(outwards, v.normal) < 0;
        back = std::min(back, v.position.z);
        left = std::min(left, v.position.x);
        rightEdge = std::max(rightEdge, v.position.x);
    }
    CHECK(badNormals == 0 && inward == 0);
    CHECK(near(back, -playerDepth(cfg)) && near(left, 0.0f) && near(rightEdge, kSceneWidth));
    return TEST_RESULT();
}
