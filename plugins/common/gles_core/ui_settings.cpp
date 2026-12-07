#include "ui_settings.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "ui_assets.h"

#include <cstdio>
#include <memory>
#include <mutex>

namespace cdp3d {

namespace {

struct Loaded {
    const cdpack::UiResources* owner{nullptr};
    CameraConfig camera;
    SequenceConfig sequence;
    PileSettings pile;
    QualitySettings quality[3];
    FinishStyle finishes[4];
    std::vector<std::string> errors;
};

void readCamera(const nlohmann::json& doc, CameraConfig& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/camera.json", "", errors);
    f.num("fov_deg", out.fovDeg, 5, 60);
    f.num("pitch_deg", out.pitchDeg, -15, 15);
    f.flag("parallax", out.parallax);
    f.num("parallax_yaw_deg", out.parallaxYawDeg, 0, 10);
    f.num("parallax_pitch_deg", out.parallaxPitchDeg, 0, 10);
    f.num("idle_period_s", out.idlePeriodS, 2, 600);
    f.num("idle_amplitude_deg", out.idleAmplitudeDeg, 0, 10);
}

void readSequence(const nlohmann::json& doc, SequenceConfig& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/sequences.json", "", errors);
    f.num("recoil_ms", out.recoilMs, 0, 10000);
    f.num("open_ms", out.openMs, 0, 10000);
    f.num("disc_ms", out.discMs, 0, 10000);
    f.num("close_ms", out.closeMs, 0, 10000);
    f.num("return_ms", out.returnMs, 0, 10000);
    f.num("cover_wait_ms", out.coverWaitMs, 0, 20000);
    f.num("yaw_deg", out.yawDeg, -80, 80);
    f.num("pitch_deg", out.pitchDeg, -80, 80);
    f.num("depth_ratio", out.depthRatio, 0.1f, 2);
    f.num("depth_ratio_telephone", out.phoneDepthRatio, 0.02f, 0.5f);
    f.num("body_roughness", out.bodyRoughness, 0.05f, 1);
    f.num("fit_margin", out.fitMargin, 0, 0.5f);
    f.num("disc_drop_height", out.discDropHeight, 0, 3000);
    f.num("disc_turns", out.discTurns, 0, 10);
    float body[3] = {0, 0, 0};
    if (f.numbers("body_color", body, 3)) {
        out.bodyColor = Rgb::bytes(static_cast<int>(body[0]), static_cast<int>(body[1]),
                                   static_cast<int>(body[2]));
    }
}

void readPile(const nlohmann::json& doc, PileSettings& out, std::vector<std::string>& errors) {
    const cdpack::Fields f(doc, "commun/pile.json", "", errors);
    f.num("marge", out.margin, 0, 200);
    f.num("hauteur_pied", out.footHeight, 0, 200);
    f.num("pause_ms", out.pauseMs, 0, 5000);
    const cdpack::Fields foot = f.child("pied");
    foot.num("largeur", out.footWidth, 1, 400);
    foot.num("retrait", out.footInset, 0, 400);
    foot.num("longueur", out.footLength, 1, 400);
    foot.num("recul", out.footSetback, 0, 200);
    foot.num("coin", out.footCorner, 0, 50);
    foot.num("biseau", out.footBevel, 0, 20);
    foot.numbers("couleur", out.footColor, 3);
    if (2 * out.margin + kPileCount * (kCompactFormat.height + out.footHeight) > kMaxStackHeight) {
        errors.push_back("commun/pile.json : la pile de trois appareils compacts dépasse " +
                         std::to_string(static_cast<int>(kMaxStackHeight)) + " unités de haut");
    }
}

void readQuality(const nlohmann::json& doc, QualitySettings (&out)[3], std::vector<std::string>& errors) {
    const cdpack::Fields root(doc, "commun/qualite.json", "", errors);
    const char* const names[3] = {"basse", "moyenne", "haute"};
    for (int i = 0; i < 3; ++i) {
        const cdpack::Fields f = root.child(names[i]);
        f.flag("halo", out[i].halo);
        f.flag("details", out[i].details);
        f.integer("segments_coin", out[i].cornerSegments, 2, 32);
        f.integer("segments_plaque", out[i].plateSegments, 2, 32);
        f.integer("occlusion", out[i].occlusionSize, 128, 4096);
        f.integer("texture_max", out[i].finishSize, 128, 2048);
        f.flag("normales", out[i].finishNormals);
        f.integer("dents", out[i].teeth, 6, 360);
    }
}

void readFinishes(const nlohmann::json& doc, FinishStyle (&out)[4], std::vector<std::string>& errors) {
    const cdpack::Fields root(doc, "commun/finitions.json", "", errors);
    const Finish all[4] = {Finish::Champagne, Finish::Silver, Finish::Black, Finish::Mahogany};
    for (int i = 0; i < 4; ++i) {
        const cdpack::Fields f = root.child(finishName(all[i]));
        const auto color = [&f](const char* key, Rgb& rgb) {
            float v[3] = {0, 0, 0};
            if (f.numbers(key, v, 3)) {
                rgb = Rgb::bytes(static_cast<int>(v[0]), static_cast<int>(v[1]), static_cast<int>(v[2]));
            }
        };
        color("base", out[i].base);
        color("reflets", out[i].specular);
        color("encre", out[i].ink);
        color("voyant_eteint", out[i].ledOff);
        f.num("encre_alpha", out[i].inkAlpha, 0, 1);
        f.num("ton_bouton", out[i].buttonTone, 0.1f, 5);
        f.num("ton_biseau", out[i].edgeTone, 0.1f, 10);
    }
}

std::mutex mutex;

// Relu quand le service partagé change
const Loaded& loaded() {
    static Loaded current;
    const std::shared_ptr<cdpack::UiResources> resources = cdpack::sharedResources();
    if (current.owner == resources.get() && resources) {
        return current;
    }
    current = Loaded();
    current.owner = resources.get();
    const auto load = [&](const char* path, auto&& read) {
        nlohmann::json doc;
        std::string error;
        if (readPackJson(path, doc, error)) {
            read(doc);
        } else {
            current.errors.push_back(error);
        }
    };
    load("commun/camera.json", [&](const nlohmann::json& d) { readCamera(d, current.camera, current.errors); });
    load("commun/sequences.json", [&](const nlohmann::json& d) { readSequence(d, current.sequence, current.errors); });
    load("commun/pile.json", [&](const nlohmann::json& d) { readPile(d, current.pile, current.errors); });
    load("commun/qualite.json", [&](const nlohmann::json& d) { readQuality(d, current.quality, current.errors); });
    load("commun/finitions.json", [&](const nlohmann::json& d) { readFinishes(d, current.finishes, current.errors); });
    for (const std::string& line : current.errors) {
        std::fprintf(stderr, "[interface] %s\n", line.c_str());
    }
    return current;
}

} // namespace

const CameraConfig& packCamera() {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().camera;
}
const SequenceConfig& packSequence() {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().sequence;
}
const PileSettings& pileSettings() {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().pile;
}
const QualitySettings& qualitySettings(Quality quality) {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().quality[static_cast<int>(quality)];
}
FinishStyle packFinishStyle(Finish finish) {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().finishes[finish == Finish::Silver ? 1 : finish == Finish::Black ? 2 : finish == Finish::Mahogany ? 3 : 0];
}
std::vector<std::string> settingsErrors() {
    std::lock_guard<std::mutex> lock(mutex);
    return loaded().errors;
}

} // namespace cdp3d
