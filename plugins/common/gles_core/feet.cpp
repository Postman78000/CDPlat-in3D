#include "feet.h"

#include "embedded.h"
#include "geometry.h"
#include "ui_settings.h"

namespace cdp3d {

bool FeetRenderer::create(SceneFormat format, float depth, std::string& error) {
    destroy();
    format_ = format;
    depth_ = depth;
    // Noir mat : la matière « intérieur de tiroir » du métal, sans reflet ni teinte de finition
    if (!program_.create(embedded::metal_vert, embedded::metal_frag,
                         "#define QUALITY 1\n#define MATTE\n", error)) {
        return false;
    }
    feet_.upload(applianceFeet(format, depth, 6));
    return true;
}

void FeetRenderer::destroy() {
    program_.destroy();
    feet_.destroy();
}

void FeetRenderer::draw(const StackFrame& frame) {
    if (!ready()) {
        return;
    }
    program_.use();
    program_.set("uViewProj", frame.viewProjection);
    program_.set("uRotation", frame.rotation);
    program_.set("uEye", frame.eye);
    program_.set("uModel", glm::mat4(1));
    const PileSettings& pile = pileSettings();
    program_.set("uColor", glm::vec3(pile.footColor[0], pile.footColor[1], pile.footColor[2]));
    program_.set("uOpacity", 1.0f);
    program_.set("uDim", 0.0f);
    feet_.draw(stats_);
}

std::vector<glm::vec3> FeetRenderer::points() const {
    std::vector<glm::vec3> out;
    const PileSettings& pile = pileSettings();
    for (const float x : {pile.footInset, format_.width - pile.footInset}) {
        for (const float z : {-pile.footSetback, -(depth_ - pile.footSetback)}) {
            out.push_back({x, -pile.footHeight, z});
        }
    }
    return out;
}

} // namespace cdp3d
