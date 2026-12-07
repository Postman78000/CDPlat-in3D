#include "equalizer.h"

#include "platform_paths.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <mutex>

namespace cdp {

namespace {

constexpr float kFrequencies[kEqBands] = {
    20,   25,   31.5f, 40,   50,   63,   80,   100,  125,  160,   200,
    250,  315,  400,   500,  630,  800,  1000, 1250, 1600, 2000,  2500,
    3150, 4000, 5000,  6300, 8000, 10000, 12500, 16000, 20000};
const char* const kLabels[kEqBands] = {
    "20",  "25",  "31",   "40",  "50",  "63",   "80",   "100", "125", "160",  "200",
    "250", "315", "400",  "500", "630", "800",  "1k",   "1,25k", "1,6k", "2k", "2,5k",
    "3,15k", "4k", "5k",  "6,3k", "8k", "10k", "12,5k", "16k", "20k"};

constexpr float kQ = 4.318f;   // largeur d'un tiers d'octave
constexpr float kMinActiveDb = 0.05f;

} // namespace

float eqBandFrequency(int band) { return kFrequencies[std::clamp(band, 0, kEqBands - 1)]; }
std::string eqBandLabel(int band) { return kLabels[std::clamp(band, 0, kEqBands - 1)]; }

// ------------------------------------------------------------------ styles
namespace {

constexpr int kStyleBands = 10;
constexpr float kStyleFrequencies[kStyleBands] = {31.5f, 63, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};

struct Style {
    const char* id;
    float gains[kStyleBands];
};

constexpr Style kStyles[kEqStyleCount] = {
    {"rock", {5, 4, 3, 1, -1, -1, 2, 4, 5, 5}},
    {"pop", {-2, -1, 1, 3, 4, 3, 1, -1, -2, -2}},
    {"jazz", {3, 2, 1, 2, -2, -2, 0, 1, 2, 3}},
    {"classique", {4, 3, 2, 2, -1, -1, 0, 2, 3, 4}},
    {"danse", {6, 5, 2, 0, 0, -3, -4, -4, 0, 0}},
    {"hiphop", {5, 5, 3, 3, -1, -1, 2, -1, 3, 3}},
    {"metal", {5, 4, 0, -3, -2, 0, 4, 6, 6, 5}},
    {"blues", {3, 3, 2, 0, -1, -1, 1, 2, 3, 3}},
    {"country", {2, 1, 0, 1, 2, 2, 3, 3, 3, 3}},
    {"electro", {5, 4, 1, -1, -3, 1, 2, 3, 5, 5}},
};

} // namespace

const char* eqStyleId(int style) { return kStyles[std::clamp(style, 0, kEqStyleCount - 1)].id; }

EqGains eqStyleGains(int style) {
    const Style& s = kStyles[std::clamp(style, 0, kEqStyleCount - 1)];
    EqGains out{};
    for (int band = 0; band < kEqBands; ++band) {
        const float f = eqBandFrequency(band);
        float gain = s.gains[0];
        if (f >= kStyleFrequencies[kStyleBands - 1]) {
            gain = s.gains[kStyleBands - 1];
        } else {
            for (int i = 0; i + 1 < kStyleBands; ++i) {
                if (f >= kStyleFrequencies[i] && f < kStyleFrequencies[i + 1]) {
                    const float t = std::log(f / kStyleFrequencies[i]) /
                                    std::log(kStyleFrequencies[i + 1] / kStyleFrequencies[i]);
                    gain = s.gains[i] + (s.gains[i + 1] - s.gains[i]) * t;
                    break;
                }
            }
        }
        out[static_cast<size_t>(band)] = std::round(gain / kEqStepDb) * kEqStepDb;
    }
    return out;
}

// ------------------------------------------------------------------ réglages
void EqualizerSettings::setGain(int band, float db) {
    if (band < 0 || band >= kEqBands) {
        return;
    }
    const float rounded = std::round(std::clamp(db, -kEqRangeDb, kEqRangeDb) / kEqStepDb) * kEqStepDb;
    const int tenths = static_cast<int>(std::lround(rounded * 10.0f));
    if (tenths_[band].exchange(tenths) != tenths) {
        version_.fetch_add(1, std::memory_order_release);
    }
}

float EqualizerSettings::gain(int band) const {
    if (band < 0 || band >= kEqBands) {
        return 0;
    }
    return static_cast<float>(tenths_[band].load(std::memory_order_relaxed)) / 10.0f;
}

EqGains EqualizerSettings::gains() const {
    EqGains out{};
    for (int i = 0; i < kEqBands; ++i) {
        out[i] = gain(i);
    }
    return out;
}

void EqualizerSettings::setGains(const EqGains& gains) {
    for (int i = 0; i < kEqBands; ++i) {
        setGain(i, gains[i]);
    }
}

void EqualizerSettings::reset() { setGains(EqGains{}); }

void EqualizerSettings::setEnabled(bool enabled) {
    if (enabled_.exchange(enabled) != enabled) {
        version_.fetch_add(1, std::memory_order_release);
    }
}

bool EqualizerSettings::active() const {
    if (!enabled()) {
        return false;
    }
    for (int i = 0; i < kEqBands; ++i) {
        if (std::fabs(gain(i)) >= kMinActiveDb) {
            return true;
        }
    }
    return false;
}

bool EqualizerSettings::load(const std::filesystem::path& file) {
    std::ifstream in(file);
    if (!in.is_open()) {
        return false;
    }
    try {
        nlohmann::json data;
        in >> data;
        if (!data.is_object() || !data.contains("bandes") || !data["bandes"].is_array() ||
            data["bandes"].size() != static_cast<size_t>(kEqBands)) {
            return false;
        }
        EqGains gains{};
        for (int i = 0; i < kEqBands; ++i) {
            if (!data["bandes"][i].is_number()) {
                return false;
            }
            gains[i] = data["bandes"][i].get<float>();
        }
        setGains(gains);
        if (data.contains("actif") && data["actif"].is_boolean()) {
            setEnabled(data["actif"].get<bool>());
        }
        return true;
    } catch (const nlohmann::json::exception&) {
        return false;
    }
}

bool EqualizerSettings::save(const std::filesystem::path& file) const {
    std::error_code ignored;
    std::filesystem::create_directories(file.parent_path(), ignored);
    nlohmann::json bands = nlohmann::json::array();
    for (int i = 0; i < kEqBands; ++i) {
        bands.push_back(gain(i));
    }
    std::ofstream out(file, std::ios::trunc);
    if (!out.is_open()) {
        return false;
    }
    out << nlohmann::json{{"actif", enabled()}, {"frequences", [] {
                               nlohmann::json f = nlohmann::json::array();
                               for (int i = 0; i < kEqBands; ++i) {
                                   f.push_back(eqBandFrequency(i));
                               }
                               return f;
                           }()},
                          {"bandes", bands}}.dump(1);
    return static_cast<bool>(out);
}

// ------------------------------------------------------------------ fichiers
EqualizerSettings& equalizerSettings(EqDevice device) {
    static EqualizerSettings cd, tuner, usb;
    return device == EqDevice::Cd ? cd : device == EqDevice::Tuner ? tuner : usb;
}

namespace {

// CDPLAT_IN3D_STATE_DIR (tests, diagnostic) remplace le dossier des réglages
std::filesystem::path settingsPath(const std::string& name) {
    const char* state = std::getenv("CDPLAT_IN3D_STATE_DIR");
    return (state && *state ? pathFromUtf8(state) : settingsDir()) / name;
}

const char* deviceName(EqDevice device) {
    return device == EqDevice::Cd ? "cd" : device == EqDevice::Tuner ? "tuner" : "usb";
}

// Fichier à lire : celui de l'appareil, à défaut le fichier commun des versions précédentes
std::filesystem::path existing(const std::filesystem::path& file, const char* shared) {
    std::error_code ignored;
    return std::filesystem::exists(file, ignored) ? file : settingsPath(shared);
}

struct AlbumCurve {
    std::mutex mutex;
    bool active{false};
    bool edited{false};   // à reprendre par le lecteur USB
    int style{-1};
    EqGains applied{};    // dernière courbe de l'album
    EqGains user{};       // réglages de l'utilisateur, à remettre
};

AlbumCurve& album() {
    static AlbumCurve curve;
    return curve;
}

bool loadDevice(EqDevice device) {
    return equalizerSettings(device).load(existing(equalizerFile(device), "egaliseur.json"));
}

} // namespace

std::filesystem::path equalizerFile(EqDevice device) {
    return settingsPath(std::string("egaliseur_") + deviceName(device) + ".json");
}

std::filesystem::path equalizerPresetFile(EqDevice device) {
    return settingsPath(std::string("egaliseur_preset_") + deviceName(device) + ".json");
}

void syncEqualizerFromDisk(EqDevice device) {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    if (!(a.active && device == EqDevice::Usb)) {
        loadDevice(device);
    }
}

bool saveEqualizerToDisk(EqDevice device) {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    EqualizerSettings& settings = equalizerSettings(device);
    if (!(a.active && device == EqDevice::Usb)) {
        return settings.save(equalizerFile(device));
    }
    if (settings.gains() != a.applied) {
        a.applied = settings.gains();
        a.style = -1;
        a.edited = true;
    }
    EqualizerSettings user;
    user.setGains(a.user);
    user.setEnabled(settings.enabled());
    return user.save(equalizerFile(device));
}

bool savePreset(EqDevice device) {
    return equalizerSettings(device).save(equalizerPresetFile(device));
}

bool presetExists(EqDevice device) {
    std::error_code ignored;
    return std::filesystem::exists(existing(equalizerPresetFile(device), "egaliseur_preset.json"),
                                   ignored);
}

bool loadPreset(EqDevice device) {
    EqualizerSettings& settings = equalizerSettings(device);
    const bool wasEnabled = settings.enabled();
    if (!settings.load(existing(equalizerPresetFile(device), "egaliseur_preset.json"))) {
        return false;
    }
    settings.setEnabled(wasEnabled);   // un préréglage ne change pas l'interrupteur
    return true;
}

void beginAlbumCurve(const EqGains& gains, int style) {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    EqualizerSettings& settings = equalizerSettings(EqDevice::Usb);
    if (!a.active) {
        loadDevice(EqDevice::Usb);
        a.user = settings.gains();
        a.active = true;
    }
    settings.setGains(gains);
    a.applied = settings.gains();
    a.style = style;
    a.edited = false;
}

void endAlbumCurve() {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    if (a.active) {
        equalizerSettings(EqDevice::Usb).setGains(a.user);
        a.active = a.edited = false;
    }
}

bool albumCurve(int& style) {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    style = a.style;
    return a.active;
}

bool takeAlbumCurveEdit(EqGains& gains) {
    AlbumCurve& a = album();
    std::lock_guard<std::mutex> lock(a.mutex);
    if (!a.active || !a.edited) {
        return false;
    }
    a.edited = false;
    gains = a.applied;
    return true;
}

// ------------------------------------------------------------------ filtre
Equalizer::Equalizer(EqualizerSettings& settings) : settings_(settings) {}

void Equalizer::reset() noexcept {
    for (Biquad& filter : filters_) {
        filter.z1[0] = filter.z1[1] = filter.z2[0] = filter.z2[1] = 0;
    }
}

// Biquad « peaking » (cahier de Robert Bristow-Johnson)
void Equalizer::update(unsigned rate) noexcept {
    anyUsed_ = false;
    const double pi = 3.14159265358979323846;
    for (int i = 0; i < kEqBands; ++i) {
        const float db = settings_.gain(i);
        const double f0 = kFrequencies[i];
        used_[i] = std::fabs(db) >= kMinActiveDb && f0 < 0.45 * rate;
        if (!used_[i]) {
            continue;
        }
        anyUsed_ = true;
        const double a = std::pow(10.0, db / 40.0);
        const double w0 = 2 * pi * f0 / rate;
        const double alpha = std::sin(w0) / (2.0 * kQ);
        const double cs = std::cos(w0);
        const double a0 = 1 + alpha / a;
        Biquad& f = filters_[i];
        f.b0 = static_cast<float>((1 + alpha * a) / a0);
        f.b1 = static_cast<float>(-2 * cs / a0);
        f.b2 = static_cast<float>((1 - alpha * a) / a0);
        f.a1 = static_cast<float>(-2 * cs / a0);
        f.a2 = static_cast<float>((1 - alpha / a) / a0);
    }
    rate_ = rate;
    version_ = settings_.version();
}

void Equalizer::process(float* frames, size_t frameCount, unsigned rate) noexcept {
    if (!settings_.enabled() || rate == 0) {
        return;
    }
    if (version_ != settings_.version() || rate_ != rate) {
        update(rate);
    }
    if (!anyUsed_) {
        return;
    }
    for (int band = 0; band < kEqBands; ++band) {
        if (!used_[band]) {
            continue;
        }
        Biquad& f = filters_[band];
        for (size_t i = 0; i < frameCount; ++i) {
            for (int c = 0; c < 2; ++c) {
                float& sample = frames[i * 2 + c];
                const float out = f.b0 * sample + f.z1[c];
                f.z1[c] = f.b1 * sample - f.a1 * out + f.z2[c];
                f.z2[c] = f.b2 * sample - f.a2 * out;
                sample = out;
            }
        }
    }
}

void Equalizer::process(int16_t* frames, size_t frameCount, unsigned rate) noexcept {
    if (!settings_.enabled() || rate == 0) {
        return;
    }
    if (version_ != settings_.version() || rate_ != rate) {
        update(rate);
    }
    if (!anyUsed_) {
        return;
    }
    // Par blocs : conversion en virgule flottante sans allocation
    float block[512 * 2];
    for (size_t done = 0; done < frameCount;) {
        const size_t count = std::min<size_t>(512, frameCount - done);
        for (size_t i = 0; i < count * 2; ++i) {
            block[i] = static_cast<float>(frames[done * 2 + i]) / 32768.0f;
        }
        process(block, count, rate);
        for (size_t i = 0; i < count * 2; ++i) {
            const float scaled = std::clamp(block[i], -1.0f, 1.0f) * 32767.0f;
            frames[done * 2 + i] = static_cast<int16_t>(std::lround(scaled));
        }
        done += count;
    }
}

} // namespace cdp
