#include "quality.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace cdp3d {

namespace {

constexpr double kSlowFrameMs = 20.0;
constexpr double kWindowMs = 1000.0;
constexpr int kSlowWindowsBeforeDowngrade = 5;

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}

} // namespace

const char* qualityName(Quality quality) {
    switch (quality) {
        case Quality::Low:    return "low";
        case Quality::Medium: return "medium";
        case Quality::High:   return "high";
    }
    return "low";
}

bool parseQuality(const std::string& text, Quality& out) {
    for (const Quality q : {Quality::Low, Quality::Medium, Quality::High}) {
        if (text == qualityName(q)) {
            out = q;
            return true;
        }
    }
    return false;
}

Quality qualityForRenderer(const std::string& glRenderer) {
    const std::string r = lowercase(glRenderer);
    for (const char* weak : {"videocore iv", "vc4", "mali-400", "mali400", "mali-450", "mali450",
                             "lima"}) {
        if (contains(r, weak)) {
            return Quality::Low;
        }
    }
    for (const char* middle : {"v3d", "videocore", "powervr", "mali", "adreno"}) {
        if (contains(r, middle)) {
            return Quality::Medium;
        }
    }
    return Quality::High;
}

bool isSoftwareRenderer(const std::string& glRenderer) {
    const std::string r = lowercase(glRenderer);
    for (const char* name : {"llvmpipe", "softpipe", "swiftshader",
                             "microsoft basic render driver", "software rasterizer"}) {
        if (contains(r, name)) {
            return true;
        }
    }
    return false;
}

double percentile(std::vector<double> values, double p) {
    if (values.empty()) {
        return 0;
    }
    std::sort(values.begin(), values.end());
    const double position = std::clamp(p, 0.0, 1.0) * static_cast<double>(values.size() - 1);
    return values[static_cast<size_t>(std::ceil(position))];
}

bool QualityMonitor::addFrame(double nowMs, double frameMs) {
    if (windowStart_ < 0) {
        windowStart_ = nowMs;
    }
    window_.push_back(frameMs);
    if (nowMs - windowStart_ < kWindowMs) {
        return false;
    }
    slowWindows_ = percentile(window_, 0.95) > kSlowFrameMs ? slowWindows_ + 1 : 0;
    window_.clear();
    windowStart_ = nowMs;
    if (slowWindows_ < kSlowWindowsBeforeDowngrade) {
        return false;
    }
    slowWindows_ = 0;
    return true;
}

void QualityMonitor::reset() {
    window_.clear();
    windowStart_ = -1;
}

} // namespace cdp3d
