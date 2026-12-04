#include "radio/ui/instruments.h"

#include "plugins/common/ui_pack/json_fields.h"
#include "plugins/common/ui_pack/style_cache.h"

namespace webradio {

namespace {

void read(const nlohmann::json& doc, InstrumentSettings& out, std::vector<std::string>& errors) {
    const auto it = doc.find("instruments");
    if (it == doc.end() || !it->is_object()) {
        errors.push_back("appareils/tuner/scene.json : /instruments manquant");
        return;
    }
    const cdpack::Fields f(*it, "appareils/tuner/scene.json", "/instruments", errors);
    float value = 0;
    const auto take = [&](const char* key, double& target, float low, float high) {
        if (f.num(key, value, low, high)) {
            target = value;
        }
    };
    take("vu_pas_s", out.vuStep, 0.0005f, 0.1f);
    take("vu_amortissement", out.vuDamping, 0.1f, 0.99f);
    take("vu_pulsation", out.vuPulsation, 1, 200);
    take("vu_min_db", out.vuMinDb, -60, 0);
    take("vu_max_db", out.vuMaxDb, 0, 20);
    take("cadran_pulsation", out.dialPulsation, 1, 200);
}

} // namespace

const InstrumentSettings& instrumentSettings() {
    return cdpack::cachedStyle<InstrumentSettings>("appareils/tuner/scene.json", &read);
}

} // namespace webradio
