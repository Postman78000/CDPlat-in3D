#pragma once

// Moteur audio du lecteur USB sans périphérique, pour les tests

#include "test_check.h"

#include "core/platform_paths.h"
#include "usb/audio/audio_engine.h"
#include "usb/audio/offline_output.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace usbtest {

constexpr double kPi = 3.14159265358979323846;
constexpr double kAmplitude = 0.25;
constexpr double kToneHz = 997.0;

inline std::filesystem::path data(const std::string& name) {
    return cdp::pathFromUtf8(CDP_TEST_DATA) / cdp::pathFromUtf8(name);
}

inline std::vector<std::filesystem::path> files(const std::vector<std::string>& names) {
    std::vector<std::filesystem::path> out;
    for (const std::string& name : names) {
        out.push_back(data(name));
    }
    return out;
}

inline std::unique_ptr<cdpaac::AacDecoderChain> systemAac(std::vector<std::string> order = {}) {
    return std::make_unique<cdpaac::AacDecoderChain>(
        cdpaac::AacDecoderChain::system(std::move(order), {}));
}

// Machine sans aucun décodeur AAC
inline std::unique_ptr<cdpaac::AacDecoderChain> noAac() {
    return std::make_unique<cdpaac::AacDecoderChain>(
        std::vector<std::string>{},
        [](const std::string&) { return std::unique_ptr<cdpaac::IAacDecoder>(); });
}

struct Rig {
    std::shared_ptr<cdpusb::OfflineOutput::State> state =
        std::make_shared<cdpusb::OfflineOutput::State>();
    std::unique_ptr<cdpusb::AudioEngine> engine;
    std::vector<float> sound;                  // stéréo entrelacée
    std::vector<cdpusb::EngineEvent> events;

    explicit Rig(unsigned rate = 44100, cdpusb::EngineOptions options = defaults(),
                 std::unique_ptr<cdpaac::AacDecoderChain> aac = noAac()) {
        state->rate = rate;
        engine = std::make_unique<cdpusb::AudioEngine>(
            std::make_unique<cdpusb::OfflineOutput>(state), std::move(aac), options);
    }

    // Volume 100 et sans ReplayGain : le son sort tel quel
    static cdpusb::EngineOptions defaults() {
        cdpusb::EngineOptions options;
        options.volume = 100;
        options.replayGain.mode = cdpusb::ReplayGainMode::Off;
        return options;
    }

    size_t frames() const { return sound.size() / 2; }
    float left(size_t frame) const { return sound[frame * 2]; }

    void collect() {
        for (cdpusb::EngineEvent& event : engine->takeEvents()) {
            events.push_back(std::move(event));
        }
    }

    int count(cdpusb::EngineEvent::Type type) const {
        return static_cast<int>(std::count_if(
            events.begin(), events.end(), [type](const auto& e) { return e.type == type; }));
    }

    bool ended() const {
        return count(cdpusb::EngineEvent::Type::Finished) > 0 ||
               count(cdpusb::EngineEvent::Type::Failed) > 0;
    }

    void sync() {
        CHECK(engine->sync(10000));
        collect();
    }

    // Attend que `condition` soit vraie, 10 s au plus
    template <typename Condition>
    bool waitFor(Condition condition) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (std::chrono::steady_clock::now() < end) {
            collect();
            if (condition()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

    // Rend au moins `wanted` trames de plus, ou jusqu'à la fin de la file
    void pump(size_t wanted) {
        const size_t target = frames() + wanted;
        waitFor([&] {
            // Comme un périphérique, qui demande du son sans cesse : la file
            // reprend la place abandonnée par un déplacement
            state->pull(0, sound);
            while (frames() < target) {
                const size_t available =
                    engine->renderableFrames(std::min<size_t>(1024, target - frames()));
                if (available == 0) {
                    break;
                }
                state->pull(available, sound);
            }
            return frames() >= target || ended();
        });
    }

    void playAll(const std::vector<std::filesystem::path>& queue) {
        engine->play(queue);
        sync();
        pump(static_cast<size_t>(state->rate) * 120);
        CHECK(ended());
    }
};

inline double tone(size_t frame, unsigned rate) {
    return kAmplitude * std::sin(2.0 * kPi * kToneHz * static_cast<double>(frame) / rate);
}

// Plus grand écart avec le sinus attendu entre deux trames
inline double residual(const Rig& rig, size_t from, size_t to) {
    double worst = 0;
    for (size_t i = from; i < std::min(to, rig.frames()); ++i) {
        worst = std::max(worst, std::fabs(rig.left(i) - tone(i, rig.state->rate)));
    }
    return worst;
}

inline double peak(const Rig& rig, size_t from, size_t to) {
    double worst = 0;
    for (size_t i = from; i < std::min(to, rig.frames()); ++i) {
        worst = std::max(worst, static_cast<double>(std::fabs(rig.left(i))));
    }
    return worst;
}

// Fréquence d'après les passages par zéro
inline double frequency(const Rig& rig, size_t from, size_t count) {
    std::vector<double> crossings;
    for (size_t i = from + 1; i < std::min(from + count, rig.frames()); ++i) {
        const double a = rig.left(i - 1), b = rig.left(i);
        if (a < 0 && b >= 0) {
            crossings.push_back(static_cast<double>(i - 1) + a / (a - b));
        }
    }
    if (crossings.size() < 2) {
        return 0;
    }
    return static_cast<double>(crossings.size() - 1) * rig.state->rate /
           (crossings.back() - crossings.front());
}

} // namespace usbtest
