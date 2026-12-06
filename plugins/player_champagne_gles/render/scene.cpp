#include "core/transport_leds.h"
#include "plugins/common/ui_pack/messages.h"
#include "gles_core/scene_colors.h"
#include "scene.h"

#include "../core/cd_tray.h"
#include "../core/facade.h"
#include "gles_core/finish.h"
#include "gles_core/ui_assets.h"
#include "gles_core/ui_settings.h"
#include "embedded.h"


#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <map>

namespace cdp3d {

namespace {


glm::vec3 vec(Rgb c) { return {c.r, c.g, c.b}; }
glm::vec4 rgba(float r, float g, float b, float a = 1) {
    return {r / 255, g / 255, b / 255, a};
}
// Centre d'un rectangle de la mise en page, en coordonnées monde ; `height` : hauteur de la scène
glm::vec3 worldCenterIn(const Rect& r, float z, float height) {
    return {r.cx(), height - r.cy(), z};
}

glm::mat4 placeIn(const glm::mat4& base, const Rect& r, float z, float height) {
    return glm::scale(glm::translate(base, worldCenterIn(r, z, height)), {r.w, r.h, 1.0f});
}

// Texte rasterisé, retraité seulement quand son contenu change
struct Label {
    Surface surface;
    Texture texture;
    std::string key;

    // true si le contenu doit être redessiné (dans une surface vidée)
    bool begin(const std::string& newKey, float width, float height, float scale) {
        const std::string full = newKey + '|' + std::to_string(scale);
        if (full == key && texture.valid()) {
            return false;
        }
        key = full;
        surface.reset(width, height, scale);
        return true;
    }
    void commit() { texture.upload(surface); }
};

// Origine du défilement d'un texte : remise à zéro quand il change
struct Scroll {
    std::string text;
    double since{-1};

    long long ticks(const std::string& value, double nowMs) {
        if (since < 0 || value != text) {
            text = value;
            since = nowMs;
        }
        return static_cast<long long>((nowMs - since) / cdp3d::sceneConstants().tickMs);
    }
    void reset() { since = -1; }
};

} // namespace

struct SceneRenderer::Impl {
    SceneLayout layout;
    Scene3dConfig config;
    PopupLayouts popups;
    Quality quality{Quality::Low};
    TrueTypeFont font;
    std::vector<unsigned char> fontData;   // octets de la police : vivent autant qu'elle

    Program metal, button, textured, halo, equalizer, glass;
    Program trayFace, matte, discShine;
    FinishStyle finishColors{finishStyle(Finish::Champagne)};
    FinishTextures finishImages;
    Texture finishSurface, finishNormals;
    bool mapped{false};
    std::string finishNote;
    glm::vec3 finishAverage{0};
    Mesh trayFaceMesh, trayFaceEdge, trayBody, trayRecess, discMesh, playerBody;
    glm::mat4 rotation{1};                 // rotation du lecteur
    std::vector<glm::vec3> framePoints;    // à garder dans la fenêtre
    Opening trayOpening;
    bool trayReady{false};
    glm::mat4 trayNode{1};

    Mesh volumeSkirt, volumeCap;
    KnobMeshes volumeKnob;
    Mesh face, floors, lips, screws, drawerFlap, trayGroove, segments, unitQuad;

    // Mêmes noms que les fonctions libres, avec la hauteur de la scène de ce lecteur
    glm::vec3 worldCenter(const Rect& r, float z) const {
        return worldCenterIn(r, z, config.format.height);
    }
    glm::mat4 place(const glm::mat4& base, const Rect& r, float z) const {
        return placeIn(base, r, z, config.format.height);
    }
    std::map<std::string, std::unique_ptr<Mesh>> plates;   // solides par dimensions

    Texture brush, brushRound, matcapTexture, occlusion, icons, white, shadow, glow;
    Texture covers[2];
    int currentCover{0};
    bool coverPresent[2]{false, false};

    Label lineOne, lineTwo, drawerLabel, overlay, pinText;
    std::map<std::string, std::unique_ptr<Label>> captions;   // libellés des touches de bascule
    std::vector<std::unique_ptr<Label>> btLines;
    Label irRows[3];
    std::map<std::string, std::unique_ptr<Label>> keyLabels;
    Scroll lcdScroll, loadingScroll, irScroll;

    // Contenu conservé pendant l'animation de fermeture d'une popup
    ViewState btView, pinView, irView;

    std::vector<float> levels;
    std::vector<float> shown;
    double levelsAt{0};
    std::string overlayText;

    FrameStats frame;
    glm::mat4 viewProjection{1};
    glm::vec3 eye{0};
    float dim{0};
    float pixelScale{1};

    Impl(const SceneLayout& l, const Scene3dConfig& c) : layout(l), config(c), popups(l) {
        finishColors = finishStyle(config.finish);
        for (size_t i = 0; i < popups.bt.lines.size(); ++i) {
            btLines.push_back(std::make_unique<Label>());
        }
        levels.assign(32, 0);
        shown.assign(32, 0);
    }

    const Mesh& plate(float width, float height, float radius, float bevel, float top,
                      float bottom) {
        const std::string key = std::to_string(width) + 'x' + std::to_string(height) + 'x' +
                                std::to_string(radius) + 'x' + std::to_string(top) + 'x' +
                                std::to_string(bottom);
        std::unique_ptr<Mesh>& slot = plates[key];
        if (!slot) {
            slot = std::make_unique<Mesh>();
            slot->upload(extrudedPlate(width, height, radius, bevel, top, bottom,
                                       qualitySettings(quality).plateSegments));
        }
        return *slot;
    }

    // Avant les programmes : leur variante dépend de la présence des textures
    void loadFinish() {
        mapped = false;
        finishNote.clear();
        if (config.textureDir.empty()) {
            return;
        }
        const QualitySettings& level = qualitySettings(quality);
        mapped = loadPackFinishTextures(config.textureDir, config.finish, level.finishSize,
                                        level.finishNormals, finishImages, finishNote);
        if (mapped) {
            finishAverage = vec(finishImages.average);
        }
    }

    // Couleur d'une surface métallique : gain sur la texture, ou teinte unie.
    // `tone` est l'assombrissement de cette surface (0,93 : la plaque)
    glm::vec3 surfaceColor(float tone) const {
        if (mapped) {
            return glm::vec3(tone / 0.93f);
        }
        return vec(config.finish == Finish::Champagne ? config.facade.color : finishColors.base) * tone;
    }

    bool createPrograms(std::string& error) {
        const std::string q = "#define QUALITY " + std::to_string(static_cast<int>(quality)) + "\n";
        const std::string m = mapped ? "#define MAPPED\n" : "";
        const std::string h = qualitySettings(quality).halo ? "#define HALO\n" : "";
        if (!trayFace.create(embedded::metal_vert, embedded::metal_frag,
                             q + m + "#define TRAY_FACE\n", error) ||
            !matte.create(embedded::metal_vert, embedded::metal_frag,
                          q + "#define MATTE\n", error) ||
            !discShine.create(embedded::metal_vert, embedded::metal_frag,
                              q + "#define DISC\n", error)) {
            return false;
        }
        return metal.create(embedded::metal_vert, embedded::metal_frag, q + m, error) &&
               button.create(embedded::metal_vert, embedded::metal_frag,
                             q + "#define BUTTON\n", error) &&
               textured.create(embedded::textured_vert, embedded::textured_frag, "", error) &&
               halo.create(embedded::textured_vert, embedded::textured_frag, h, error) &&
               equalizer.create(embedded::equalizer_vert, embedded::equalizer_frag, "", error) &&
               glass.create(embedded::textured_vert, embedded::glass_frag, "", error);
    }

    bool createAssets(std::string& error) {
        const FormatScope formatScope(config.format);   // uv de la façade, ombres
        const int segmentsPerCorner = qualitySettings(quality).cornerSegments;
        const FacadeMeshes meshes = buildFacade(layout, config, segmentsPerCorner);
        face.upload(meshes.face);
        floors.upload(meshes.floors);
        lips.upload(meshes.lips);
        screws.upload(meshes.screws);
        segments.upload(equalizerMesh(layout.equalizer, layout.equalizerColumns,
                                      layout.equalizerRows, config.format));
        unitQuad.upload(quad(1, 1));
        if (layout.slider.rotary) {
            const int teeth = qualitySettings(quality).teeth;
            volumeKnob = knobMeshes(layout.slider.zone.w / 2, layout.slider.rotaryHeight, teeth,
                                    segmentsPerCorner);
            volumeSkirt.upload(volumeKnob.skirt);
            volumeCap.upload(volumeKnob.cap);
        }
        std::vector<Opening> shaded = meshes.openings;
        trayReady = config.tray.enabled && meshes.hasDrawer;
        if (trayReady) {
            trayOpening = meshes.openings.back();
            const CdTrayMeshes tray = buildCdTray(config.tray, trayOpening, segmentsPerCorner, config.format);
            trayFaceMesh.upload(tray.face);
            if (!tray.faceEdge.indices.empty()) {
                trayFaceEdge.upload(tray.faceEdge);
            }
            trayBody.upload(tray.body);
            trayRecess.upload(tray.recess);
            discMesh.upload(buildCdDisc(config.tray, trayOpening));
            playerBody.upload(
                buildPlayerBody(config.facadeShape.cornerRadius,
                                config.facadeShape.thickness,
                                playerDepth(config.sequence), segmentsPerCorner, config.format));
            std::vector<glm::vec3> open;
            const glm::mat4 node = cdTrayNode(config.tray, trayOpening, CdTrayPose{1.0f});
            for (const MeshData* mesh : {&tray.face, &tray.faceEdge, &tray.body, &tray.recess}) {
                for (const Vertex& v : mesh->vertices) {
                    open.push_back(glm::vec3(node * glm::vec4(v.position, 1.0f)));
                }
            }
            framePoints = playerBoundingPoints(config.sequence, config.buttonShape.height, open);
            // Pas d'ombre sur la face du tiroir : même teinte qu'autour. Avec un
            // jeu, l'ombre extérieure souligne le contour de la fente
            if (cdTrayFaceGap(config.tray, trayOpening) > 0) {
                trayGroove.upload(tray.groove);
                shaded.back().outsideShadeOnly = true;
            } else {
                shaded.pop_back();
            }
        }
        const Rect& drawer = config.facadeShape.drawer;
        if (!trayReady && drawer.w > 20 && drawer.h > 20) {
            drawerFlap.upload(extrudedPlate(drawer.w - 10, drawer.h - 10, 5, 2, -2, -cdp3d::sceneConstants().drawerDepth,
                                            segmentsPerCorner));
        }

        if (mapped) {
            finishSurface.upload(finishImages.surface, Wrap::Repeat, true);
            if (finishImages.normals.width > 0) {
                finishNormals.upload(finishImages.normals, Wrap::Repeat, true);
            }
            finishImages = FinishTextures();
        }
        // Brossage des touches, matcap, ombre et halo : images du pack (commun/textures.json)
        struct Named {
            const char* name;
            Texture* texture;
        };
        for (const Named& item : {Named{"brosse", &brush}, Named{"brosse_ronde", &brushRound},
                                  Named{"matcap", &matcapTexture}, Named{"ombre", &shadow},
                                  Named{"halo_rond", &glow}}) {
            PackTexture loaded;
            if (!loadPackTexture(item.name, quality, loaded, error)) {
                return false;
            }
            item.texture->upload(loaded.image, loaded.wrap, loaded.mipmaps);
        }
        const int ao = qualitySettings(quality).occlusionSize;
        {
            const FormatScope scope(config.format);
            occlusion.upload(facadeOcclusion(ao, ao / 2, shaded), Wrap::Clamp, true);
        }
        const ImageData atlas = loadIconAtlas("cd", kIconColumns, kIconRows, error);
        if (atlas.width == 0) {
            return false;
        }
        icons.upload(atlas, Wrap::Clamp, true);
        const uint8_t whitePixel[4] = {255, 255, 255, 255};
        white.upload(1, 1, whitePixel, Wrap::Clamp, false);
        return true;
    }

    // Reflets verticaux de la façade : calés sur la scène standard (1024 unités), ils n'ont pas de
    // sens sur une scène compacte
    float sheenScale() const { return config.format.width == kStandardFormat.width ? 1.0f : 0.0f; }

    // ------------------------------------------------------------ dessin
    void useMetal(Program& program, const Texture& brushTexture, float opacity, float dimming) {
        program.use();
        program.set("uViewProj", viewProjection);
        program.set("uEye", eye);
        program.set("uRotation", rotation);
        program.set("uTile", packTextureScale("brosse"));
        program.set("uBrush", 0);
        program.set("uMatcap", 1);
        program.set("uOcclusion", 2);
        program.set("uOpacity", opacity);
        program.set("uDim", dimming);
        program.set("uSpecTint", vec(finishColors.specular));
        if (mapped) {
            program.set("uFinish", 4);
            program.set("uNormalMap", 5);
            program.set("uFinishTile", config.finishTile);
            program.set("uMapped", 0.0f);
            finishSurface.bind(4);
            if (finishNormals.valid()) {
                finishNormals.bind(5);
            }
        }
        brushTexture.bind(0);
        matcapTexture.bind(1);
        occlusion.bind(2);
    }

    void metalMesh(const Mesh& mesh, const glm::mat4& model, glm::vec3 color, float strength,
                   float roughness, float occlusionStrength, float sheen,
                   bool finished = false) {
        if (mapped) {
            metal.set("uMapped", finished ? 1.0f : 0.0f);
        }
        metal.set("uModel", model);
        metal.set("uColor", color);
        metal.set("uBrushStrength", strength);
        metal.set("uRoughness", roughness);
        metal.set("uOcclusionStrength", occlusionStrength);
        metal.set("uSheen", sheen * sheenScale());
        mesh.draw(frame);
    }

    void texturedMesh(const Mesh& mesh, const Texture& texture, const glm::mat4& model,
                      glm::vec4 tint, float opacity, float dimming, bool withHalo = false) {
        Program& program = withHalo ? halo : textured;
        program.use();
        program.set("uViewProj", viewProjection);
        program.set("uModel", model);
        program.set("uTexture", 0);
        program.set("uTint", tint);
        program.set("uOpacity", opacity);
        program.set("uDim", dimming);
        if (withHalo) {
            program.set("uTexel", glm::vec2(0));
        }
        texture.bind(0);
        mesh.draw(frame);
    }

    void solid(const glm::mat4& base, const Rect& r, float z, glm::vec4 color, float opacity,
               float dimming) {
        texturedMesh(unitQuad, white, place(base, r, z), color, opacity, dimming);
    }

    void label(const glm::mat4& base, const Rect& r, float z, const Label& text, float opacity,
               float dimming, bool withHalo = false) {
        if (!text.texture.valid() || opacity <= 0) {
            return;
        }
        if (withHalo && qualitySettings(quality).halo) {
            halo.use();
            halo.set("uViewProj", viewProjection);
            halo.set("uModel", place(base, r, z));
            halo.set("uTexture", 0);
            halo.set("uTint", glm::vec4(1));
            halo.set("uOpacity", opacity);
            halo.set("uDim", dimming);
            halo.set("uTexel", glm::vec2(2.2f / r.w, 2.2f / r.h));
            text.texture.bind(0);
            unitQuad.draw(frame);
        } else {
            texturedMesh(unitQuad, text.texture, place(base, r, z), glm::vec4(1), opacity,
                         dimming);
        }
    }

    void drawFacade() {
        const MaterialConfig& m = config.facade;
        useMetal(metal, brush, 1, dim);
        const glm::mat4 identity(1);
        metalMesh(face, identity, surfaceColor(0.93f), m.brushStrength, m.roughness, 0.9f, 1.0f,
                  true);
        metalMesh(floors, identity, surfaceColor(0.38f), m.brushStrength * 0.5f, 0.7f, 0.8f,
                  0.4f, true);
        // Mêmes lèvres que le tuner et le lecteur USB : la teinte suit la finition
        metalMesh(lips, identity, surfaceColor(1.06f), 0.2f, 0.3f, 0.0f, 0.8f, true);
        if (config.facadeShape.screws) {
            metalMesh(screws, identity, surfaceColor(0.72f), 0.2f, 0.2f, 0.0f, 0.3f, true);
        }
        const Rect& drawer = config.facadeShape.drawer;
        if (!trayReady && drawer.w > 20 && drawer.h > 20) {
            metalMesh(drawerFlap, glm::translate(identity, worldCenter(drawer, 0)),
                      surfaceColor(0.82f), m.brushStrength, m.roughness, 0.0f, 0.8f, true);
        }
    }

    // Boîtier gris métallique : même éclairage que la façade, reflets neutres
    void drawBody() {
        useMetal(metal, brush, 1, dim);
        metal.set("uSpecTint", glm::vec3(1.0f));
        metalMesh(playerBody, glm::mat4(1), vec(config.sequence.bodyColor), 0.04f,
                  config.sequence.bodyRoughness, 0.0f, 0.0f);
        metal.set("uSpecTint", vec(finishColors.specular));
    }

    void useMatte() {
        matte.use();
        matte.set("uViewProj", viewProjection);
        matte.set("uRotation", rotation);
        matte.set("uOpacity", 1.0f);
        matte.set("uDim", dim);
    }

    // Tiroir CD : face de la même matière que la façade, intérieur noir mat
    void drawTray(const Animator& animator, double nowMs) {
        trayNode = glm::mat4(1);
        if (!trayReady) {
            return;
        }
        const CdTrayPose pose = animator.tray(nowMs);
        trayNode = cdTrayNode(config.tray, trayOpening, pose);
        const MaterialConfig& m = config.facade;
        // Mêmes réglages que la plaque de la façade : raccord invisible
        useMetal(trayFace, brush, 1, dim);
        trayFace.set("uModel", trayNode);
        trayFace.set("uColor", surfaceColor(0.93f));
        if (mapped) {
            trayFace.set("uMapped", 1.0f);
        }
        trayFace.set("uBrushStrength", m.brushStrength);
        trayFace.set("uRoughness", m.roughness);
        trayFace.set("uOcclusionStrength", 0.9f);
        trayFace.set("uSheen", sheenScale());
        trayFaceMesh.draw(frame);
        if (trayFaceEdge.vertexCount() > 0) {
            trayFace.set("uColor", surfaceColor(0.93f) * finishColors.edgeTone);
            trayFaceEdge.draw(frame);
        }
        if (cdTrayFaceGap(config.tray, trayOpening) > 0) {
            useMatte();
            matte.set("uModel", cdTrayNode(config.tray, trayOpening, {}));
            matte.set("uColor", glm::vec3(0.022f));
            trayGroove.draw(frame);
        }
        if (pose.closed()) {
            return;   // l'intérieur est entièrement caché
        }
        // Masque le fond métallique de l'ouverture, et ce qui est encore rentré
        solid(glm::mat4(1), config.facadeShape.drawer, -cdp3d::sceneConstants().drawerDepth + 0.1f, rgba(6, 6, 6), 1,
              dim);
        useMatte();
        matte.set("uModel", trayNode);
        matte.set("uColor", glm::vec3(0.070f));
        trayBody.draw(frame);
        matte.set("uColor", glm::vec3(0.045f));
        trayRecess.draw(frame);
        if (pose.discVisible) {
            discShine.use();
            discShine.set("uViewProj", viewProjection);
            discShine.set("uEye", eye);
            discShine.set("uRotation", rotation);
            discShine.set("uModel",
                          cdTrayDiscModel(config.tray, config.sequence, trayOpening, pose));
            discShine.set("uSpin", cdTrayDiscSpin(config.sequence, pose));
            // Disque imprimé : la pochette, à la même échelle (12 cm de côté)
            const bool printed = pose.discPrinted && coverPresent[currentCover];
            discShine.set("uPrinted", printed ? 1.0f : 0.0f);
            discShine.set("uCover", 0);
            (printed ? covers[currentCover] : white).bind(0);
            discShine.set("uOpacity", 1.0f);
            discShine.set("uDim", dim);
            discMesh.draw(frame);
        }
    }

    // Inscription gravée sur le volet du tiroir
    void drawDrawerLabel() {
        const Rect& drawer = config.facadeShape.drawer;
        if (drawer.w <= 120 || drawer.h <= 60) {
            return;
        }
        const Rect area{drawer.cx() - 52, drawer.cy() - 28, 104, 56};
        if (drawerLabel.begin("disc", area.w, area.h, pixelScale)) {
            const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };
            const Rgba ink{byte(finishColors.ink.r), byte(finishColors.ink.g), byte(finishColors.ink.b),
                           byte(finishColors.inkAlpha)};
            const auto centred = [&](const std::string& text, float y, float size, float spacing) {
                const float width = font.textWidth(text, size, spacing);
                font.draw(drawerLabel.surface, text.c_str(), (area.w - width) / 2, y, size, ink, spacing);
            };
            centred(cdpack::text("cd.gravure.compact"), 14, 15, 1.5f);
            centred("disc", 37, 31, 0);
            drawerLabel.commit();
        }
        if (trayReady) {
            // L'inscription suit la face avant du tiroir
            const glm::mat4 follow =
                trayNode * glm::translate(glm::mat4(1), glm::vec3(-trayOpening.center, 0.0f));
            label(follow, area, 0.2f, drawerLabel, 1, dim);
        } else {
            label(glm::mat4(1), area, -1.8f, drawerLabel, 1, dim);
        }
    }

    // Touches de bascule vers les autres appareils : icône à gauche et libellé, comme sur le
    // lecteur USB et le tuner (EF-NAV-02)
    static std::string captionOf(const std::string& name) {
        return name == "tuner" ? cdpack::text("commun.legende.tuner")
               : name == "usb" ? cdpack::text("commun.legende.usb")
               : name == "cd" ? cdpack::text("commun.legende.cd")
               : name == "eq" ? cdpack::text("commun.legende.egaliseur") : std::string();
    }

    void drawButtonCaptions(const Animator& animator, double nowMs) {
        const ButtonShape& shape = config.buttonShape;
        for (const ButtonLayout& item : layout.buttons) {
            const std::string caption = captionOf(item.name);
            if (caption.empty()) {
                continue;
            }
            const ButtonStyle style = config.style(item.name);
            const ButtonVisual visual = animator.button(item.name, nowMs);
            const Rect body = item.rect.inset(shape.margin);
            const float sink = visual.press * shape.travel * visual.travel;
            std::unique_ptr<Label>& slot = captions[item.name];
            if (!slot) {
                slot = std::make_unique<Label>();
            }
            // La touche EQ n'a pas d'icône : son libellé est centré
            const bool plain = item.name == "eq" || item.name == "cd";
            const Rect area = plain ? body : Rect{body.x + body.w * 0.48f, body.y, body.w * 0.46f, body.h};
            const glm::vec3 off = config.finish == Finish::Champagne ? vec(style.ledOff)
                                                                      : vec(finishColors.ledOff);
            const glm::vec3 tint = glm::mix(off, vec(style.ledOn), std::clamp(visual.led, 0.0f, 1.0f));
            const auto byte = [](float v) { return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
            const Rgba ink{byte(tint.x), byte(tint.y), byte(tint.z), 255};
            if (slot->begin(std::string(caption) + std::to_string(ink.r) + std::to_string(ink.g) +
                                std::to_string(ink.b),
                            area.w, area.h, pixelScale)) {
                const float start = plain ? (area.w - font.textWidth(caption, 13.0f, 1.5f)) / 2 : 0.0f;
                font.draw(slot->surface, caption, start, area.h / 2, plain ? 13.0f : 12.5f, ink,
                          plain ? 1.5f : 2.0f);
                slot->commit();
            }
            // Libellé plein quand la touche est allumée, atténué au repos (§0.2)
            label(glm::mat4(1), area, shape.height - sink + 0.4f, *slot,
                  cdp::labelAlpha(visual.led > 0.5f || (item.name == "eq" && visual.enabled > 0.5f)), dim);
        }
    }

    void drawButtons(const ViewState& view, const Animator& animator, double nowMs) {
        const ButtonShape& shape = config.buttonShape;
        const MaterialConfig& m = config.button;
        useMetal(button, m.concentric ? brushRound : brush, 1, dim);
        button.set("uIcons", 3);
        icons.bind(3);
        // Brossage propre aux boutons, à la teinte de la finition
        const glm::vec3 tint =
            mapped ? finishAverage
                   : vec(config.finish == Finish::Champagne ? m.color : finishColors.base);
        button.set("uColor", tint * (0.92f * finishColors.buttonTone));
        button.set("uSpecTint", vec(finishColors.specular));
        button.set("uBrushStrength", m.brushStrength);
        button.set("uRoughness", m.roughness);
        button.set("uOcclusionStrength", 0.0f);
        button.set("uSheen", 0.45f * sheenScale());
        button.set("uConcentric", m.concentric ? 1.0f : 0.0f);
        for (const ButtonLayout& item : layout.buttons) {
            const ButtonStyle style = config.style(item.name);
            const ButtonVisual visual = animator.button(item.name, nowMs);
            const Rect body = item.rect.inset(shape.margin);
            const Mesh& mesh = plate(body.w, body.h, item.round ? body.w / 2 : shape.cornerRadius, shape.bevel,
                                     shape.height, -shape.wellDepth);
            const int icon = iconIndex(item.name == "mute"
                                           ? (view.muted && view.volumeEnabled ? "speaker_off" : "speaker")
                                           : style.icon);
            const bool captioned = !captionOf(item.name).empty();
            const float cell = captioned ? std::min(body.h * 0.70f, body.w * 0.30f)
                                         : std::min(body.h, body.w) * (config.format.width == kStandardFormat.width ? 0.82f : 0.62f);
            button.set("uSize", glm::vec2(body.w, body.h));
            button.set("uIconRect",
                       glm::vec4(static_cast<float>(std::max(icon, 0) % kIconColumns) / kIconColumns,
                                 static_cast<float>(std::max(icon, 0) / kIconColumns) / kIconRows,
                                 1.0f / kIconColumns, 1.0f / kIconRows));
            button.set("uIconBox", glm::vec4(captioned ? 0.30f : 0.5f, 0.5f,
                                             icon < 0 ? 0.0001f : cell / 2 / body.w,
                                             icon < 0 ? 0.0001f : cell / 2 / body.h));
            button.set("uLedOn", vec(style.ledOn));
            button.set("uLedOff", vec(config.finish == Finish::Champagne
                                          ? style.ledOff
                                          : finishColors.ledOff));
            button.set("uLed", visual.led);
            button.set("uEnabled", visual.enabled);
            button.set("uPress", visual.press);
            button.set("uRing", visual.ring);
            const float sink = visual.press * shape.travel * visual.travel;
            button.set("uModel", glm::translate(glm::mat4(1), worldCenter(item.rect, -sink)));
            mesh.draw(frame);
        }
        drawButtonCaptions(animator, nowMs);
    }

    // Anneau lumineux autour des petits boutons ronds : halo posé sur la façade, que le bouton
    // recouvre au centre
    void drawButtonRings(const Animator& animator, double nowMs) {
        const ButtonShape& shape = config.buttonShape;
        for (const ButtonLayout& item : layout.buttons) {
            if (!item.round) {
                continue;
            }
            const ButtonVisual visual = animator.button(item.name, nowMs);
            if (visual.led < 0.02f) {
                continue;   // le halo n'apparaît que bouton allumé (périphérique Bluetooth connecté)
            }
            const Rect body = item.rect.inset(shape.margin);
            const glm::vec3 color = vec(config.style(item.name).ledOn);
            const float opacity = visual.led;
            texturedMesh(unitQuad, glow, place(glm::mat4(1), body.inset(-body.w * 0.34f), 0.2f),
                         glm::vec4(color, 1), opacity, dim);
        }
    }

    // Inscription « VOLUME » gravée au-dessus du curseur, centrée sur la rainure, comme sur le
    // tuner et le lecteur USB
    Label volumeLabel;
    void drawVolumeLabel(const VolumeSliderLayout& s) {
        const bool standard = config.format.width == kStandardFormat.width;
        const float size = standard ? 12.0f : 10.0f;
        const float spacing = standard ? 3.0f : 1.5f;
        const Rect area{s.groove.cx() - 36, s.groove.y - (standard ? 30.0f : 34.0f), 72, 14};
        if (volumeLabel.begin("volume", area.w, area.h, pixelScale)) {
            const auto byte = [](float v) { return static_cast<uint8_t>(v * 255.0f + 0.5f); };
            const Rgba ink{byte(finishColors.ink.r), byte(finishColors.ink.g), byte(finishColors.ink.b),
                           byte(finishColors.inkAlpha)};
            const std::string volumeText = cdpack::text("commun.volume");
            const float width = font.textWidth(volumeText, size, spacing);
            font.draw(volumeLabel.surface, volumeText.c_str(), (area.w - width) / 2, area.h / 2, size, ink,
                      spacing);
            volumeLabel.commit();
        }
        label(glm::mat4(1), area, 0.3f, volumeLabel, 1, dim);
    }

    // Bouton rotatif de volume (même geste que le curseur : glisser vers le haut augmente) :
    // jupe moletée, capuchon brossé et repère, 270 degrés de course comme sur le tuner
    void drawVolumeKnob(const ViewState& view) {
        const VolumeSliderLayout& s = layout.slider;
        const glm::mat4 identity(1);
        const bool detailed = qualitySettings(quality).details;
        if (detailed) {
            texturedMesh(unitQuad, shadow, place(identity, s.zone.inset(-14), 0.10f), glm::vec4(1), 0.50f,
                         dim);
        }
        const float degrees = -135.0f + 2.7f * static_cast<float>(view.volume);
        const glm::vec3 center = worldCenter(s.zone, 0.2f);
        const glm::vec3 base =
            (mapped ? finishAverage : vec(config.finish == Finish::Champagne ? config.button.color
                                                                              : finishColors.base)) *
            finishColors.buttonTone;
        useMetal(metal, brush, 1, dim);
        const glm::mat4 at = glm::translate(identity, center);
        metalMesh(volumeSkirt, glm::rotate(at, glm::radians(-degrees), {0.0f, 0.0f, 1.0f}),
                  base * 1.0f, 0.28f, 0.3f, 0.0f, 0.2f);
        metalMesh(volumeCap, at, base * 1.25f, 0.24f, 0.8f, 0.0f, 0.35f, true);
        // Repère : trait du bord du capuchon vers le centre, tourné avec le bouton
        const float from = volumeKnob.capRadius * 0.45f;
        const float to = volumeKnob.capRadius * 0.86f;
        const float width = std::max(2.4f, s.zone.w / 2 * 0.07f);
        const glm::mat4 turn =
            glm::translate(glm::rotate(glm::translate(identity, glm::vec3(center.x, center.y, 0)),
                                       glm::radians(-degrees), {0.0f, 0.0f, 1.0f}),
                           glm::vec3(-center.x, -center.y, 0));
        const Rect mark{s.zone.cx() - width / 2, s.zone.cy() - to, width, to - from};
        solid(turn, mark, volumeKnob.capTop + 0.6f, glm::vec4(vec(finishColors.ink), 1),
              view.volumeEnabled ? 1.0f : 0.5f, dim);
    }

    // Curseur de volume : rainure en creux, partie pleine éclairée, poignée en relief
    void drawVolumeSlider(const ViewState& view) {
        const VolumeSliderLayout& s = layout.slider;
        if (!s.present) {
            return;
        }
        const glm::mat4 identity(1);
        if (qualitySettings(quality).details) {
            drawVolumeLabel(s);   // niveau bas : budget d'appels de dessin
        }
        if (s.rotary) {
            drawVolumeKnob(view);
            return;
        }
        // Niveau bas : budget d'appels de dessin (§7.2), sans liseré, ombre ni repère
        const bool detailed = qualitySettings(quality).details;
        if (detailed) {
            solid(identity, s.groove.inset(-1.5f), 0.25f, glm::vec4(color3("sillon_bord"), 1), 1, dim);
        }
        solid(identity, s.groove, 0.35f, glm::vec4(color3("sillon"), 1), 1, dim);
        const float knobY = volumeKnobCenterY(s, view.volume);
        if (view.volumeEnabled) {
            const glm::vec3 lit = vec(config.style("mute").ledOn) * (view.muted ? 0.35f : 0.9f);
            solid(identity, {s.groove.x + 1, knobY, s.groove.w - 2, s.groove.y + s.groove.h - knobY},
                  0.45f, glm::vec4(lit, 1), 1, dim);
        }
        const float grip = view.sliderHeld ? 1.0f : 0.0f;
        const Rect knob{s.groove.cx() - s.knobWidth / 2, knobY - s.knobHeight / 2, s.knobWidth,
                        s.knobHeight};
        if (detailed) {
            texturedMesh(unitQuad, shadow, place(identity, knob.inset(-6), 0.15f), glm::vec4(1), 0.40f,
                         dim);
        }
        useMetal(metal, brush, 1, dim);
        const Mesh& mesh = plate(knob.w, knob.h, 5, 2, 9.0f - 1.5f * grip, -2);
        metalMesh(mesh, glm::translate(identity, worldCenter(knob, 0)),
                  (mapped ? finishAverage : vec(config.finish == Finish::Champagne ? config.button.color
                                                                                    : finishColors.base)) *
                      (0.98f * finishColors.buttonTone),
                  0.28f, 0.5f, 0.0f, 0.5f);
        if (detailed) {
            solid(identity, {knob.x + 5, knob.cy() - 0.8f, knob.w - 10, 1.6f}, 9.4f,
                  glm::vec4(vec(finishColors.ink), 1), 0.8f, dim);
        }
    }

    // Ombre portée sur la façade, resserrée quand le bouton s'enfonce
    void drawShadows(const Animator& animator, double nowMs) {
        drawButtonRings(animator, nowMs);
        for (const ButtonLayout& item : layout.buttons) {
            const float press =
                std::clamp(animator.button(item.name, nowMs).press, 0.0f, 1.0f);
            const float spread = 14 - 8 * press;
            const float drop = 7 - 5 * press;
            Rect r = item.rect.inset(-spread);
            r.x += drop * 0.4f;
            r.y += drop;
            if (item.round) {
                // Petit bouton rond : ombre ronde, la tache rectangulaire serait visible
                texturedMesh(unitQuad, glow, place(glm::mat4(1), item.rect.inset(-8), 0.15f),
                             glm::vec4(0, 0, 0, 1), 0.5f - 0.15f * press, dim);
                continue;
            }
            texturedMesh(unitQuad, shadow, place(glm::mat4(1), r, 0.15f), glm::vec4(1),
                         0.46f - 0.10f * press, dim);
        }
    }

    void drawDisplays(const ViewState& view, const Animator& animator, const Camera& camera,
                      double nowMs) {
        const glm::mat4 identity(1);
        const float light = animator.backlight(nowMs);
        const glm::vec3 background = vec(config.lcdBackground);
        const glm::vec3 lit = background * (0.62f + 0.55f * light);
        const Rect window = layout.lcdFrame.inset(-1);
        solid(identity, window, -cdp3d::sceneConstants().lcdDepth, glm::vec4(lit, 1), 1, dim);

        const float contentZ = -cdp3d::sceneConstants().lcdDepth + 0.6f;
        const float opacity = animator.lcdOpacity(nowMs);

        // Deux lignes de texte, aux mêmes positions que l'interface 2D
        const bool apart = layout.msg2.y > layout.msg1.y;
        const float half = std::floor(layout.lcdTop.h / 2);
        const float lineWidth = std::floor(layout.lcdTop.w * 0.9f);
        const Rect one{layout.msg1.x, layout.msg1.y, lineWidth,
                       apart ? layout.msg2.y - layout.msg1.y : half};
        const Rect two{layout.msg2.x, layout.msg2.y, lineWidth,
                       apart ? layout.lcdTop.y + layout.lcdTop.h - layout.msg2.y : half};
        if (view.lcdEnabled && opacity > 0) {
            const lcd::Config cfg;
            if (lineOne.begin(view.lcdTop, one.w, one.h, pixelScale)) {
                lcd::renderScroll(lineOne.surface, view.lcdTop, 0, false, cfg);
                lineOne.commit();
            }
            const bool fixed = isFixedMessage(view, two.w);
            const long long ticks = lcdScroll.ticks(view.lcdBottom, nowMs);
            const std::string key =
                view.lcdBottom + (fixed ? std::string("|f") : "|" + std::to_string(ticks));
            if (lineTwo.begin(key, two.w, two.h, pixelScale)) {
                lcd::renderScroll(lineTwo.surface, view.lcdBottom, ticks, !fixed, cfg);
                lineTwo.commit();
            }
            const float textOpacity = opacity * std::max(light, view.lcdMessage ? 1.0f : 0.25f);
            label(identity, one, contentZ, lineOne, textOpacity, dim, true);
            label(identity, two, contentZ, lineTwo, textOpacity, dim, true);
        }

        if (view.eqEnabled && opacity > 0) {
            equalizer.use();
            equalizer.set("uViewProj", viewProjection);
            equalizer.set("uModel", glm::translate(identity, {0.0f, 0.0f, contentZ}));
            equalizer.set("uLevels[0]", shown.data(), static_cast<int>(shown.size()));
            equalizer.set("uSweep", animator.eqSweep(nowMs));
            equalizer.set("uColumns", static_cast<float>(layout.equalizerColumns));
            equalizer.set("uOpacity", opacity * light);
            equalizer.set("uDim", dim);
            segments.draw(frame);
        }

        // Vitre
        glass.use();
        glass.set("uViewProj", viewProjection);
        glass.set("uModel", place(identity, layout.lcdFrame, 0.4f));
        glass.set("uShift", glm::vec2((camera.eye().x - config.format.width / 2) * 0.0012f,
                                      (camera.eye().y - config.format.height / 2) * 0.0012f));
        glass.set("uOpacity", 1.0f);
        glass.set("uDim", dim);
        gl.DepthMask(GL_FALSE);
        unitQuad.draw(frame);
        gl.DepthMask(GL_TRUE);
    }

    static bool isFixedMessage(const ViewState& view, float width) {
        // Un message temporaire reste fixe s'il tient dans la ligne
        return view.lcdMessage && lcd::textWidth(view.lcdBottom, lcd::Config()) <= width + 4;
    }

    void drawCover(const Animator& animator, double nowMs) {
        const Rect frameRect = layout.coverFrame;
        solid(glm::mat4(1), frameRect.inset(-1), -cdp3d::sceneConstants().coverDepth, rgba(7, 7, 9), 1, dim);

        const int shownIndex = animator.coverShowsNew(nowMs) ? currentCover : 1 - currentCover;
        const float opacity = animator.coverOpacity(nowMs);
        if (!coverPresent[shownIndex] || opacity <= 0) {
            return;
        }
        const Rect art = frameRect.inset(frameRect.w * 0.075f);
        const float angle = animator.coverAngle(nowMs);
        // La pochette sort de son cadre le temps de pivoter
        const float z = -cdp3d::sceneConstants().coverDepth + 0.8f + std::abs(std::sin(angle)) * art.w / 2;
        glm::mat4 model = glm::translate(glm::mat4(1), worldCenter(art, z));
        model = glm::rotate(model, angle, {0.0f, 1.0f, 0.0f});
        model = glm::scale(model, {art.w, art.h, 1.0f});
        texturedMesh(unitQuad, covers[shownIndex], model, glm::vec4(1), opacity, dim);
    }

    // ------------------------------------------------------------ popups
    glm::mat4 popupTransform(const Rect& panel, float open) const {
        const glm::vec3 center = worldCenter(panel, cdp3d::sceneConstants().popupZ);
        const float s = 0.92f + 0.08f * open;
        glm::mat4 m = glm::translate(glm::mat4(1), center + glm::vec3(0, 0, (open - 1) * 100));
        m = glm::scale(m, {s, s, 1.0f});
        return glm::translate(m, -center);
    }

    void drawPanel(const glm::mat4& base, const Rect& panel, float opacity) {
        useMetal(metal, brush, opacity, 0);
        const Mesh& body = plate(panel.w + 10, panel.h + 10, 12, 3, 0, -cdp3d::sceneConstants().popupDepth);
        metalMesh(body, glm::translate(base, worldCenter(panel, cdp3d::sceneConstants().popupZ - 0.2f)),
                  surfaceColor(0.80f), 0.4f, 0.25f, 0.0f, 0.5f, true);
    }

    void drawKey(const glm::mat4& base, const PopupKey& key, float press, float opacity,
                 bool enabled, float size, float spacing) {
        useMetal(metal, brush, opacity, 0);
        const Mesh& body = plate(key.rect.w, key.rect.h, 7, 2, 0, -cdp3d::sceneConstants().popupKeyHeight);
        const float z = cdp3d::sceneConstants().popupZ + cdp3d::sceneConstants().popupKeyHeight - press * (cdp3d::sceneConstants().popupKeyHeight - 2);
        const float tone = 1.0f - 0.18f * std::clamp(press, 0.0f, 1.0f);
        metalMesh(body, glm::translate(base, worldCenter(key.rect, z)),
                  color3("touche_popup") * tone, 0.3f, 0.3f, 0.0f, 0.0f);
        std::unique_ptr<Label>& slot = keyLabels[key.id];
        if (!slot) {
            slot = std::make_unique<Label>();
        }
        if (slot->begin(key.label + (enabled ? "+" : "-"), key.rect.w, key.rect.h, pixelScale)) {
            const float width = font.textWidth(key.label, size, spacing);
            const Rgba ink = color4(enabled ? "texte_actif" : "texte_inactif");
            font.draw(slot->surface, key.label, (key.rect.w - width) / 2, key.rect.h / 2, size,
                      ink, spacing);
            slot->commit();
        }
        label(base, key.rect, z + 0.2f, *slot, opacity, 0);
    }

    void drawBluetooth(const Animator& animator, double nowMs, float open) {
        const BtPopupLayout& layoutBt = popups.bt;
        const glm::mat4 base = popupTransform(layoutBt.panel, open);
        drawPanel(base, layoutBt.panel, open);
        solid(base, layoutBt.panel.inset(2), cdp3d::sceneConstants().popupZ, glm::vec4(vec(config.lcdBackground), 1),
              open, 0);

        lcd::Config cfg;
        const float zoom = layout.btZoom;
        cfg.dotSize = std::max(1, static_cast<int>(std::lround(2 * zoom)));
        cfg.dotGap = std::max(0, static_cast<int>(std::lround(zoom)));
        cfg.charGap = std::max(0, static_cast<int>(std::lround(2 * zoom)));
        cfg.scrollSpeedPx = std::max(1, static_cast<int>(std::lround(2 * zoom)));
        cfg.drawSeparators = false;

        const int lines = static_cast<int>(layoutBt.lines.size());
        if (btView.btLoading) {
            const int middle = lines / 2;
            const Rect& r = layoutBt.lines[static_cast<size_t>(middle)];
            Label& text = *btLines[static_cast<size_t>(middle)];
            const std::string loadingText = cdpack::text("cd.fenetre.bluetooth.chargement");
            const long long ticks = loadingScroll.ticks(loadingText, nowMs);
            if (text.begin("load" + std::to_string(ticks), r.w, r.h, pixelScale)) {
                lcd::renderScroll(text.surface, loadingText, ticks, true, cfg);
                text.commit();
            }
            label(base, r, cdp3d::sceneConstants().popupZ + 0.6f, text, open, 0, true);
            return;
        }

        const int count = static_cast<int>(btView.btItems.size());
        const int first = firstVisibleItem(count, btView.btSelected, lines);
        // Surlignage glissant vers la ligne sélectionnée
        if (btView.btSelected >= 0 && btView.btSelected < count) {
            const float position = animator.selection(nowMs) - static_cast<float>(first);
            Rect highlight = layoutBt.lines[0];
            highlight.y += std::clamp(position, 0.0f, static_cast<float>(lines - 1)) *
                           layoutBt.lineHeight;
            solid(base, highlight, cdp3d::sceneConstants().popupZ + 0.3f, rgba(255, 130, 80, 140.0f / 255), open, 0);
        }
        for (int line = 0; line < lines; ++line) {
            const int index = first + line;
            if (index < 0 || index >= count) {
                continue;
            }
            const Rect& r = layoutBt.lines[static_cast<size_t>(line)];
            const BtItem& item = btView.btItems[static_cast<size_t>(index)];
            const bool selected = index == btView.btSelected;
            Label& text = *btLines[static_cast<size_t>(line)];
            const std::string key =
                item.label + (item.connected ? "|c" : "|-") + (selected ? "s" : "");
            if (text.begin(key, r.w, r.h, pixelScale)) {
                lcd::Config own = cfg;
                if (selected) {
                    own.color = {255, 255, 255, 255};
                }
                lcd::renderLine(text.surface, item.label, item.connected, own);
                text.commit();
            }
            label(base, r, cdp3d::sceneConstants().popupZ + 0.6f, text, open, 0);
        }
    }

    void drawPin(const Animator& animator, double nowMs, float open) {
        const PinPopupLayout& pin = popups.pin;
        const glm::mat4 base = popupTransform(pin.panel, open);
        drawPanel(base, pin.panel, open);
        solid(base, pin.panel.inset(2), cdp3d::sceneConstants().popupZ, rgba(36, 36, 36), open, 0);
        solid(base, pin.digits, cdp3d::sceneConstants().popupZ + 0.2f, rgba(130, 130, 130), open, 0);
        solid(base, pin.digits.inset(1), cdp3d::sceneConstants().popupZ + 0.4f, rgba(20, 20, 20), open, 0);

        const Rect area{pin.title.x, pin.title.y, pin.title.w,
                        pin.digits.y + pin.digits.h - pin.title.y};
        const std::string digits = (pinView.pinDigits + "______").substr(0, 6);
        if (pinText.begin(digits, area.w, area.h, pixelScale)) {
            font.draw(pinText.surface, cdpack::text("cd.fenetre.pin.titre").c_str(), 0, pin.title.h / 2, 15,
                      {255, 255, 255, 255});
            font.draw(pinText.surface, digits, 10, pin.digits.y - area.y + pin.digits.h / 2, 18,
                      {120, 220, 255, 255}, 3);
            pinText.commit();
        }
        label(base, area, cdp3d::sceneConstants().popupZ + 0.7f, pinText, open, 0);

        for (const PopupKey& key : pin.keys) {
            drawKey(base, key, animator.keyPress(key.id, nowMs), open, true, 18, 0);
        }
    }

    void drawIr(const Animator& animator, double nowMs, float open) {
        const IrPopupLayout& ir = popups.ir;
        const glm::mat4 base = popupTransform(ir.panel, open);
        drawPanel(base, ir.panel, open);
        solid(base, ir.panel, cdp3d::sceneConstants().popupZ, rgba(220, 220, 220), open, 0);
        solid(base, ir.panel.inset(5), cdp3d::sceneConstants().popupZ + 0.2f, rgba(28, 28, 28), open, 0);

        struct Row {
            std::string text;
            Rgba color;
            bool background;
            glm::vec4 fill;
            bool scrolling;
        };
        const Row rows[3] = {
            {cdpack::text("cd.fenetre.ir.titre"), {255, 255, 255, 255}, true, rgba(20, 20, 20, 0.86f), false},
            {irView.irQuestion, {255, 255, 255, 255}, true, rgba(220, 90, 25, 0.86f), true},
            {irView.irStatus, {210, 255, 210, 255}, false, glm::vec4(0), false}};
        const long long ticks = irScroll.ticks(irView.irQuestion, nowMs);
        for (int i = 0; i < 3; ++i) {
            const Rect& r = ir.rows[static_cast<size_t>(i)];
            if (rows[i].background) {
                solid(base, r, cdp3d::sceneConstants().popupZ + 0.4f, rows[i].fill, open, 0);
            }
            const std::string key =
                rows[i].text + (rows[i].scrolling ? std::to_string(ticks) : std::string());
            if (irRows[i].begin(key, r.w, r.h, pixelScale)) {
                lcd::Config cfg;
                cfg.color = rows[i].color;
                cfg.scrollSpeedPx = 8;
                cfg.drawSeparators = false;
                lcd::renderScroll(irRows[i].surface, rows[i].text, ticks, rows[i].scrolling, cfg);
                irRows[i].commit();
            }
            label(base, r, cdp3d::sceneConstants().popupZ + 0.7f, irRows[i], open, 0);
        }
        for (const PopupKey& key : ir.keys) {
            const bool enabled = key.id != "ir:validate" || irView.irDecision;
            drawKey(base, key, animator.keyPress(key.id, nowMs), open, enabled, 24, 3);
        }
    }

    // Boîtier, façade, tiroir et écrans, avec la caméra déjà réglée
    void drawContents(const ViewState& view, const Animator& animator, const Camera& camera,
                      double nowMs, bool body) {
        for (const GLuint attribute : {kAttribPosition, kAttribNormal, kAttribUv}) {
            gl.EnableVertexAttribArray(attribute);
        }
        gl.Enable(GL_DEPTH_TEST);
        gl.DepthFunc(GL_LEQUAL);
        gl.Disable(GL_CULL_FACE);
        gl.Enable(GL_BLEND);
        gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

        // Opaques, puis écrans, puis éléments transparents
        drawButtons(view, animator, nowMs);
        drawFacade();
        drawVolumeSlider(view);
        if (body) {
            drawBody();
        }
        drawTray(animator, nowMs);
        drawDrawerLabel();
        gl.DepthMask(GL_FALSE);
        drawShadows(animator, nowMs);
        gl.DepthMask(GL_TRUE);
        drawCover(animator, nowMs);
        if (animator.holdingResults()) {
            // L'identification est peut-être déjà faite : l'écran ne la montre
            // pas encore
            ViewState waiting = view;
            waiting.lcdTop = cdpack::text("cd.afficheur.pret_haut");
            waiting.lcdBottom = cdpack::text("cd.afficheur.pret_bas");
            waiting.lcdMessage = false;
            drawDisplays(waiting, animator, camera, nowMs);
        } else {
            drawDisplays(view, animator, camera, nowMs);
        }
    }

    void drawOverlay(const Viewport& viewport) {
        if (overlayText.empty()) {
            return;
        }
        lcd::Config cfg;
        cfg.dotSize = 1;
        cfg.dotGap = 0;
        cfg.charGap = 1;
        cfg.drawSeparators = false;
        cfg.dotRounding = 0;
        cfg.color = {90, 255, 90, 255};
        const float width = static_cast<float>(lcd::textWidth(overlayText, cfg) + 12);
        const Rect r{4, 4, std::min(width, config.format.width - 8), 22};
        if (overlay.begin(overlayText, r.w, r.h, std::max(1.0f, viewport.scale))) {
            overlay.surface.fillRect(0, 0, r.w, r.h, {0, 0, 0, 190});
            lcd::drawText(overlay.surface, overlayText, 6, 4, cfg);
            overlay.commit();
        }
        // Dessinée sans parallaxe : le plan z = 0 coïncide avec l'écran
        label(glm::mat4(1), r, 0.5f, overlay, 1, 0);
    }
};

SceneRenderer::SceneRenderer(const SceneLayout& layout, const Scene3dConfig& config)
    : impl_(std::make_unique<Impl>(layout, config)) {}

SceneRenderer::~SceneRenderer() = default;

bool SceneRenderer::create(Quality quality, std::string& error) {
    // Les pochettes survivent à un changement de qualité
    impl_->quality = quality;
    impl_->plates.clear();
    impl_->loadFinish();
    if (!loadPackFont("fenetre", impl_->fontData, error) || !impl_->font.load(impl_->fontData.data())) {
        if (error.empty()) {
            error = "commun/polices.json : police « fenetre » illisible";
        }
        return false;
    }
    if (!impl_->createPrograms(error)) {
        return false;
    }
    if (!impl_->createAssets(error)) {
        return false;
    }
    if (gl.GetError() != GL_NO_ERROR) {
        error = cdpack::journalText("journal.hote.ressources_gl");
        return false;
    }
    return true;
}

void SceneRenderer::destroy() {
    const SceneLayout layout = impl_->layout;
    const Scene3dConfig config = impl_->config;
    impl_ = std::make_unique<Impl>(layout, config);
}

Quality SceneRenderer::quality() const { return impl_->quality; }
bool SceneRenderer::finishMapped() const { return impl_->mapped; }
const std::string& SceneRenderer::finishWarning() const { return impl_->finishNote; }

void SceneRenderer::setCover(const ImageData& cover) {
    const int next = 1 - impl_->currentCover;
    impl_->coverPresent[next] = cover.width > 0;
    if (cover.width > 0) {
        impl_->covers[next].upload(cover, Wrap::Clamp, true);
    }
    impl_->currentCover = next;
}

void SceneRenderer::setSpectrum(const std::vector<int>& levels, double nowMs) {
    Impl& s = *impl_;
    const float rows = static_cast<float>(s.layout.equalizerRows);
    const float fall = s.config.equalizerDecayMs > 0
                           ? static_cast<float>((nowMs - s.levelsAt) / s.config.equalizerDecayMs) * rows
                           : rows;
    s.levelsAt = nowMs;
    for (size_t i = 0; i < s.levels.size(); ++i) {
        const float level =
            i < levels.size() ? std::clamp(static_cast<float>(levels[i]), 0.0f, rows) : 0.0f;
        s.levels[i] = level;
        s.shown[i] = std::max(level, s.shown[i] - fall);
    }
}

void SceneRenderer::setOverlay(const std::string& text) { impl_->overlayText = text; }

bool SceneRenderer::needsFrame(const ViewState& view, double nowMs) const {
    const Impl& s = *impl_;
    const float lineWidth = std::floor(s.layout.lcdTop.w * 0.9f);
    // Défilement : une image par pas de 1/60 s
    if (view.lcdEnabled && !view.lcdHidden && !view.lcdBottom.empty() &&
        !Impl::isFixedMessage(view, lineWidth)) {
        return true;
    }
    if ((view.btVisible && view.btLoading) || view.irVisible) {
        return true;
    }
    (void)nowMs;
    return false;
}

void SceneRenderer::render(const ViewState& view, const Animator& animator, const Camera& camera,
                           const Viewport& viewport, double nowMs) {
    Impl& s = *impl_;
    s.frame = FrameStats();
    s.viewProjection = camera.viewProjection();
    s.eye = camera.eye();
    s.rotation = glm::mat4(1);
    s.dim = animator.dim(nowMs);
    s.pixelScale = std::clamp(viewport.scale, 1.0f, 2.0f);
    if (view.btVisible) {
        s.btView = view;
    }
    if (view.pinVisible) {
        s.pinView = view;
    }
    if (view.irVisible) {
        s.irView = view;
    }

    gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    gl.ClearColor(0, 0, 0, 1);
    gl.DepthMask(GL_TRUE);
    gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    const int width = static_cast<int>(std::lround(s.config.format.width * viewport.scale));
    const int height = static_cast<int>(std::lround(s.config.format.height * viewport.scale));
    gl.Viewport(static_cast<int>(std::lround(viewport.offsetX)),
                static_cast<int>(std::lround(viewport.windowHeight - viewport.offsetY)) - height,
                width, height);

    // Séquence : le lecteur recule et tourne. Au repos, rien ne change au pixel
    const float recoil = s.trayReady ? animator.recoil(nowMs) : 0.0f;
    const Camera seen = camera.damped(1.0f - recoil);
    const glm::mat4 flatProjection = camera.viewProjection();
    const glm::vec3 flatEye = camera.eye();
    if (recoil > 0) {
        // Toute la fenêtre sert au cadrage, recalculé à chaque image : un
        // redimensionnement est pris en compte aussitôt
        const ViewRect window =
            visibleRect(viewport.scale, viewport.offsetX, viewport.offsetY,
                        viewport.windowWidth, viewport.windowHeight, s.config.format);
        const Camera rest(s.config.camera, s.config.format);
        const glm::vec3 framed =
            framedCenter(s.config.sequence, s.framePoints, rest.eye(), window);
        const glm::mat4 player = playerModel(s.config.sequence, recoil, framed);
        // Le fond du boîtier doit rester devant le plan lointain
        const float deepest = framed.z - kSceneWidth - playerDepth(s.config.sequence);
        s.viewProjection = seen.viewProjection(window.left, window.right, window.bottom,
                                               window.top, deepest) *
                           player;
        s.eye = glm::vec3(glm::inverse(player) * glm::vec4(seen.eye(), 1.0f));
        s.rotation = playerRotation(s.config.sequence, recoil);
        gl.Viewport(0, 0, viewport.windowWidth, viewport.windowHeight);
    }

    s.drawContents(view, animator, camera, nowMs, recoil > 0);

    // Les popups et la surimpression ne suivent pas le lecteur
    if (recoil > 0) {
        s.viewProjection = flatProjection;
        s.eye = flatEye;
        s.rotation = glm::mat4(1);
        gl.Viewport(static_cast<int>(std::lround(viewport.offsetX)),
                    static_cast<int>(std::lround(viewport.windowHeight - viewport.offsetY)) -
                        height,
                    width, height);
    }

    // Popups, toujours au-dessus de la façade, de l'arrière vers l'avant
    const auto popup = [&](float open, void (Impl::*draw)(const Animator&, double, float)) {
        if (open > 0.001f) {
            gl.Clear(GL_DEPTH_BUFFER_BIT);
            (s.*draw)(animator, nowMs, std::min(open, 1.0f));
        }
    };
    popup(animator.btOpen(nowMs), &Impl::drawBluetooth);
    popup(animator.pinOpen(nowMs), &Impl::drawPin);
    popup(animator.irOpen(nowMs), &Impl::drawIr);
    if (!view.btVisible) {
        s.loadingScroll.reset();
    }
    if (!view.irVisible) {
        s.irScroll.reset();
    }

    if (!s.overlayText.empty()) {
        gl.Clear(GL_DEPTH_BUFFER_BIT);
        Camera flat = camera;
        s.viewProjection = flat.viewProjection();
        s.drawOverlay(viewport);
    }
    stats_ = s.frame;
}

void SceneRenderer::renderInScene(const ViewState& view, const Animator& animator,
                                  const Camera& camera, const StackFrame& frame,
                                  double nowMs) {
    Impl& s = *impl_;
    s.frame = FrameStats();
    s.viewProjection = frame.viewProjection;
    s.eye = frame.eye;
    s.rotation = frame.rotation;
    s.dim = 0;
    s.pixelScale = frame.pixelScale;
    s.drawContents(view, animator, camera, nowMs, true);
    // Ombre de contact étroite sous le boîtier posé dessus
    gl.DepthMask(GL_FALSE);
    s.solid(glm::mat4(1), {8, 0, s.config.format.width - 16, 3}, 0.6f, rgba(0, 0, 0), 0.55f, 0);
    s.solid(glm::mat4(1), {8, 3, s.config.format.width - 16, 5}, 0.6f, rgba(0, 0, 0), 0.22f, 0);
    gl.DepthMask(GL_TRUE);
    stats_ = s.frame;
}

std::vector<glm::vec3> SceneRenderer::boundingPoints() const {
    return impl_->framePoints.empty()
               ? playerBoundingPoints(impl_->config.sequence, impl_->config.buttonShape.height,
                                      {})
               : impl_->framePoints;
}

int SceneRenderer::vertexCount() const {
    const Impl& s = *impl_;
    int total = 0;
    for (const Mesh* mesh : {&s.face, &s.floors, &s.lips, &s.screws, &s.drawerFlap, &s.segments,
                             &s.trayFaceMesh, &s.trayFaceEdge, &s.trayBody, &s.trayRecess,
                             &s.trayGroove,
                             &s.discMesh, &s.playerBody}) {
        total += mesh->vertexCount();
    }
    for (const auto& plate : s.plates) {
        total += plate.second->vertexCount();
    }
    return total;
}

size_t SceneRenderer::gpuBytes() const {
    const Impl& s = *impl_;
    size_t total = 0;
    for (const Mesh* mesh : {&s.face, &s.floors, &s.lips, &s.screws, &s.drawerFlap, &s.segments,
                             &s.trayFaceMesh, &s.trayFaceEdge, &s.trayBody, &s.trayRecess,
                             &s.trayGroove,
                             &s.discMesh, &s.playerBody}) {
        total += mesh->bytes();
    }
    for (const auto& plate : s.plates) {
        total += plate.second->bytes();
    }
    for (const Texture* texture :
         {&s.finishSurface, &s.finishNormals, &s.brush, &s.brushRound, &s.matcapTexture, &s.occlusion, &s.icons, &s.shadow,
          &s.covers[0], &s.covers[1], &s.lineOne.texture, &s.lineTwo.texture,
          &s.drawerLabel.texture, &s.pinText.texture, &s.irRows[0].texture,
          &s.irRows[1].texture, &s.irRows[2].texture}) {
        total += texture->bytes();
    }
    for (const auto& line : s.btLines) {
        total += line->texture.bytes();
    }
    for (const auto& key : s.keyLabels) {
        total += key.second->texture.bytes();
    }
    return total;
}

} // namespace cdp3d
