#include "painter.h"

#include "embedded.h"
#include "geometry.h"

#include "../../../core/platform_paths.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace cdp3d {

namespace {

constexpr float kBrushTile = 512.0f;
constexpr uint32_t kSeed = 0x0CD9;

// Rectangle arrondi flou, noir (ombre) ou blanc (lueur)
ImageData blurred(bool white) {
    ImageData image;
    image.resize(64, 64);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            const float half = white ? 1.0f : 16.0f;
            const float dx = std::max(std::abs(x + 0.5f - 32) - half, 0.0f);
            const float dy = std::max(std::abs(y + 0.5f - 32) - half, 0.0f);
            const float t =
                std::clamp(1 - std::sqrt(dx * dx + dy * dy) / (white ? 30.0f : 15.0f), 0.0f, 1.0f);
            uint8_t* p = image.at(x, y);
            p[0] = p[1] = p[2] = white ? 255 : 0;
            p[3] = static_cast<uint8_t>(t * t * 255);
        }
    }
    return image;
}

} // namespace

glm::vec3 worldPoint(Point layout, float z) { return {layout.x, currentFormat().height - layout.y, z}; }

glm::mat4 placeRect(const glm::mat4& base, const Rect& r, float z) {
    return glm::scale(glm::translate(base, worldPoint({r.cx(), r.cy()}, z)), {r.w, r.h, 1.0f});
}

bool Label::begin(const std::string& newKey, float width, float height, float scale) {
    const std::string full = newKey + '|' + std::to_string(scale) + '|' +
                             std::to_string(width) + 'x' + std::to_string(height);
    if (full == key && texture.valid()) {
        return false;
    }
    key = full;
    surface.reset(width, height, scale);
    return true;
}

bool Painter::create(Quality quality, const PainterStyle& style, const ImageData& icons,
                     int iconColumns, int iconRows, const ImageData& occlusion,
                     const std::string& defines, std::string& error) {
    destroy();
    quality_ = quality;
    style_ = style;
    iconColumns_ = iconColumns;
    iconRows_ = iconRows;
    finishColors_ = finishStyle(style.finish);
    font_.load(embedded::kPopupFont);

    FinishTextures textures;
    mapped_ = false;
    warning_.clear();
    if (!style.textureDir.empty()) {
        const int size = quality == Quality::Low ? 512 : quality == Quality::Medium ? 1024 : 2048;
        mapped_ = loadFinishTextures(cdp::pathFromUtf8(style.textureDir), style.finish, size,
                                     quality != Quality::Low, textures, warning_);
        if (mapped_) {
            finishAverage_ = {textures.average.r, textures.average.g, textures.average.b};
        }
    }

    const std::string q =
        "#define QUALITY " + std::to_string(static_cast<int>(quality)) + "\n" + defines;
    const std::string m = mapped_ ? "#define MAPPED\n" : "";
    const std::string h = quality == Quality::Low ? "" : "#define HALO\n";
    if (!metal_.create(embedded::metal_vert, embedded::metal_frag, q + m, error) ||
        !key_.create(embedded::metal_vert, embedded::metal_frag, q + "#define BUTTON\n", error) ||
        !matte_.create(embedded::metal_vert, embedded::metal_frag, q + "#define MATTE\n",
                       error) ||
        !textured_.create(embedded::textured_vert, embedded::textured_frag, "", error) ||
        !halo_.create(embedded::textured_vert, embedded::textured_frag, h, error) ||
        !equalizer_.create(embedded::equalizer_vert, embedded::equalizer_frag,
                           "#define GRADIENT\n", error) ||
        !glass_.create(embedded::textured_vert, embedded::glass_frag, "", error)) {
        return false;
    }

    const int brushSize = quality == Quality::Low ? 256 : quality == Quality::Medium ? 512 : 1024;
    if (mapped_) {
        finishSurface_.upload(textures.surface, Wrap::Repeat, true);
        if (textures.normals.width > 0) {
            finishNormals_.upload(textures.normals, Wrap::Repeat, true);
        }
    }
    brush_.upload(brushedMetal(brushSize, false, kSeed), Wrap::Repeat, true);
    brushRound_.upload(brushedMetal(std::min(brushSize, 512), true, kSeed + 11), Wrap::Clamp,
                       true);
    matcap_.upload(matcap(256), Wrap::Clamp, true);
    occlusion_.upload(occlusion, Wrap::Clamp, true);
    icons_.upload(icons, Wrap::Clamp, true);
    const uint8_t whitePixel[4] = {255, 255, 255, 255};
    white_.upload(1, 1, whitePixel, Wrap::Clamp, false);
    shadow_.upload(blurred(false), Wrap::Clamp, true);
    glow_.upload(blurred(true), Wrap::Clamp, true);
    unitQuad_.upload(quad(1, 1));
    return true;
}

void Painter::destroy() {
    for (Program* program : {&metal_, &key_, &textured_, &halo_, &equalizer_, &glass_, &matte_}) {
        program->destroy();
    }
    for (Texture* texture : {&brush_, &brushRound_, &matcap_, &occlusion_, &icons_, &white_,
                             &shadow_, &glow_, &finishSurface_, &finishNormals_}) {
        texture->destroy();
    }
    unitQuad_.destroy();
    plates_.clear();
}

void Painter::begin(const glm::mat4& viewProjection, const glm::vec3& eye,
                    const glm::mat4& rotation, float dim, float pixelScale) {
    viewProjection_ = viewProjection;
    eye_ = eye;
    rotation_ = rotation;
    dim_ = dim;
    pixelScale_ = pixelScale;
    for (const GLuint attribute : {kAttribPosition, kAttribNormal, kAttribUv}) {
        gl.EnableVertexAttribArray(attribute);
    }
    gl.Enable(GL_DEPTH_TEST);
    gl.DepthFunc(GL_LEQUAL);
    gl.DepthMask(GL_TRUE);
    gl.Disable(GL_CULL_FACE);
    gl.Enable(GL_BLEND);
    gl.BlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}

glm::vec3 Painter::surfaceColor(float tone) const {
    if (mapped_) {
        return glm::vec3(tone / 0.93f);
    }
    const Rgb base = finishColors_.base;
    return glm::vec3(base.r, base.g, base.b) * tone;
}

glm::vec3 Painter::finishTint(float tone) const {
    const Rgb base = finishColors_.base;
    const glm::vec3 color = mapped_ ? finishAverage_ : glm::vec3(base.r, base.g, base.b);
    return color * (tone * finishColors_.buttonTone);
}

const Mesh& Painter::plate(float width, float height, float radius, float bevel, float top,
                           float bottom) {
    const std::string key = std::to_string(width) + 'x' + std::to_string(height) + 'x' +
                            std::to_string(radius) + 'x' + std::to_string(bevel) + 'x' +
                            std::to_string(top) + 'x' + std::to_string(bottom);
    std::unique_ptr<Mesh>& slot = plates_[key];
    if (!slot) {
        slot = std::make_unique<Mesh>();
        slot->upload(extrudedPlate(width, height, radius, bevel, top, bottom,
                                   quality_ == Quality::Low ? 4 : 8));
    }
    return *slot;
}

void Painter::useMetal(Program& program, const Texture& brush, float opacity) {
    program.use();
    program.set("uViewProj", viewProjection_);
    program.set("uEye", eye_);
    program.set("uRotation", rotation_);
    program.set("uTile", kBrushTile);
    program.set("uBrush", 0);
    program.set("uMatcap", 1);
    program.set("uOcclusion", 2);
    program.set("uOpacity", opacity);
    program.set("uDim", dim_);
    const Rgb& specular = finishColors_.specular;
    program.set("uSpecTint", glm::vec3(specular.r, specular.g, specular.b));
    brush.bind(0);
    matcap_.bind(1);
    occlusion_.bind(2);
}

void Painter::metal(const Mesh& mesh, const glm::mat4& model, glm::vec3 color, bool finished,
                    float roughness, float brushStrength, float occlusion, float sheen,
                    bool concentric, float opacity) {
    useMetal(metal_, concentric ? brushRound_ : brush_, opacity);
    if (mapped_) {
        metal_.set("uFinish", 4);
        metal_.set("uNormalMap", 5);
        metal_.set("uFinishTile", style_.finishTile);
        metal_.set("uMapped", finished ? 1.0f : 0.0f);
        finishSurface_.bind(4);
        if (finishNormals_.valid()) {
            finishNormals_.bind(5);
        }
    }
    metal_.set("uModel", model);
    metal_.set("uColor", color);
    metal_.set("uBrushStrength", brushStrength);
    metal_.set("uRoughness", roughness);
    metal_.set("uOcclusionStrength", occlusion);
    metal_.set("uSheen", sheen * sheenScale());
    mesh.draw(stats_);
}

void Painter::key(const Mesh& mesh, const glm::mat4& model, const KeyPaint& paint) {
    useMetal(key_, paint.concentric ? brushRound_ : brush_, 1);
    key_.set("uIcons", 3);
    icons_.bind(3);
    key_.set("uModel", model);
    key_.set("uColor", paint.color);
    key_.set("uBrushStrength", 0.5f);
    key_.set("uRoughness", paint.roughness);
    key_.set("uOcclusionStrength", 0.0f);
    key_.set("uSheen", paint.sheen * sheenScale());
    key_.set("uConcentric", paint.concentric ? 1.0f : 0.0f);
    key_.set("uSize", paint.size);
    const int icon = std::max(paint.icon, 0);
    key_.set("uIconRect",
             glm::vec4(static_cast<float>(icon % iconColumns_) / iconColumns_,
                       static_cast<float>(icon / iconColumns_) / iconRows_,
                       1.0f / iconColumns_, 1.0f / iconRows_));
    const bool shown = paint.icon >= 0 && paint.iconSize > 0;
    key_.set("uIconBox",
             glm::vec4(paint.iconCenter.x, paint.iconCenter.y,
                       shown ? paint.iconSize / 2 / paint.size.x : 0.0001f,
                       shown ? paint.iconSize / 2 / paint.size.y : 0.0001f));
    key_.set("uLedOn", paint.ledOn);
    key_.set("uLedOff", paint.ledOff);
    key_.set("uLed", paint.led);
    key_.set("uEnabled", paint.enabled);
    key_.set("uPress", paint.press);
    key_.set("uRing", paint.ring);
    mesh.draw(stats_);
}

void Painter::matte(const Mesh& mesh, const glm::mat4& model, glm::vec3 color, float opacity) {
    matte_.use();
    matte_.set("uViewProj", viewProjection_);
    matte_.set("uRotation", rotation_);
    matte_.set("uEye", eye_);
    matte_.set("uModel", model);
    matte_.set("uColor", color);
    matte_.set("uOpacity", opacity);
    matte_.set("uDim", dim_);
    mesh.draw(stats_);
}

void Painter::image(const Rect& r, float z, const Texture& texture, float opacity, bool halo,
                    const glm::mat4& base, glm::vec4 tint) {
    if (!texture.valid() || opacity <= 0) {
        return;
    }
    const bool glowing = halo && quality_ != Quality::Low;
    Program& program = glowing ? halo_ : textured_;
    program.use();
    program.set("uViewProj", viewProjection_);
    program.set("uModel", placeRect(base, r, z));
    program.set("uTexture", 0);
    program.set("uTint", tint);
    program.set("uOpacity", opacity);
    program.set("uDim", dim_);
    if (glowing) {
        program.set("uTexel", glm::vec2(2.0f / r.w, 2.0f / r.h));
    }
    texture.bind(0);
    // Posée sur son support : les parties transparentes ne doivent rien masquer
    // de ce qui est dessiné ensuite
    gl.DepthMask(GL_FALSE);
    unitQuad_.draw(stats_);
    gl.DepthMask(GL_TRUE);
}

void Painter::solid(const Rect& r, float z, glm::vec4 color, float opacity,
                    const glm::mat4& base) {
    image(r, z, white_, opacity, false, base, color);
}

void Painter::quadMesh(const glm::mat4& model, glm::vec4 color, float opacity) {
    textured_.use();
    textured_.set("uViewProj", viewProjection_);
    textured_.set("uModel", model);
    textured_.set("uTexture", 0);
    textured_.set("uTint", color);
    textured_.set("uOpacity", opacity);
    textured_.set("uDim", dim_);
    white_.bind(0);
    gl.DepthMask(GL_FALSE);
    unitQuad_.draw(stats_);
    gl.DepthMask(GL_TRUE);
}

void Painter::shadow(const Rect& r, float z, float opacity, const glm::mat4& base) {
    image(r, z, shadow_, opacity, false, base);
}

void Painter::led(Point center, float z, float radius, glm::vec3 color, float intensity,
                  const glm::mat4& base) {
    const Rect dot{center.x - radius, center.y - radius, 2 * radius, 2 * radius};
    const glm::vec3 body = color * (0.16f + 0.84f * intensity) + glm::vec3(0.06f);
    metal(plate(dot.w, dot.h, radius, radius * 0.45f, radius * 0.5f, 0),
          glm::translate(base, worldPoint(center, z)), glm::vec3(0.25f), false, 0.2f, 0.1f, 0,
          0);
    // Lentille émissive posée sur la demi-sphère
    const Rect lens = dot.inset(radius * 0.18f);
    image(lens, z + radius * 0.55f, glow_, 1, false, base,
          glm::vec4(glm::min(body * 1.35f, glm::vec3(1)), 1));
    solid(dot.inset(radius * 0.5f), z + radius * 0.6f, glm::vec4(body, 1), 0.9f, base);
    if (intensity > 0 && quality_ != Quality::Low) {
        image(dot.inset(-radius * 2.2f), z + radius * 0.65f, glow_, 0.55f * intensity, false,
              base, glm::vec4(color, 1));
    }
}

void Painter::halo(Point center, float z, float radius, glm::vec3 color, float opacity,
                   const glm::mat4& base) {
    const Rect area{center.x - radius, center.y - radius, 2 * radius, 2 * radius};
    image(area, z, glow_, opacity, false, base, glm::vec4(color, 1));
}

void Painter::glass(const Rect& r, float z, const glm::vec3& cameraEye, float opacity,
                    const glm::mat4& base) {
    glass_.use();
    glass_.set("uViewProj", viewProjection_);
    glass_.set("uModel", placeRect(base, r, z));
    glass_.set("uShift", glm::vec2((cameraEye.x - currentFormat().width / 2) * 0.0012f,
                                   (cameraEye.y - currentFormat().height / 2) * 0.0012f));
    glass_.set("uOpacity", opacity);
    glass_.set("uDim", dim_);
    gl.DepthMask(GL_FALSE);
    unitQuad_.draw(stats_);
    gl.DepthMask(GL_TRUE);
}

void Painter::equalizer(const Mesh& mesh, const glm::mat4& model,
                        const std::vector<float>& levels, int columns, int rows,
                        glm::vec3 color, float opacity) {
    std::vector<float> values(32, 0.0f);
    std::copy_n(levels.begin(), std::min<size_t>(levels.size(), 32), values.begin());
    equalizer_.use();
    equalizer_.set("uViewProj", viewProjection_);
    equalizer_.set("uModel", model);
    equalizer_.set("uLevels[0]", values.data(), 32);
    equalizer_.set("uSweep", 1.0f);
    equalizer_.set("uColumns", static_cast<float>(columns));
    equalizer_.set("uRows", static_cast<float>(rows));
    equalizer_.set("uColor", color);
    equalizer_.set("uOpacity", opacity);
    equalizer_.set("uDim", dim_);
    mesh.draw(stats_);
}

size_t Painter::gpuBytes() const {
    size_t total = brush_.bytes() + brushRound_.bytes() + matcap_.bytes() + occlusion_.bytes() +
                   icons_.bytes() + finishSurface_.bytes() + finishNormals_.bytes();
    for (const auto& [key, mesh] : plates_) {
        total += mesh->bytes();
    }
    return total;
}

} // namespace cdp3d
