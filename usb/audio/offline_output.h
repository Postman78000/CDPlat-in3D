#pragma once

// Sortie pilotée par l'appelant, sans périphérique : écriture dans un fichier
// et tests

#include "core/pcm_output.h"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cdpusb {

class OfflineOutput : public cdp::IPcmOutput {
public:
    // L'état est partagé : l'appelant le garde quand le moteur possède la sortie
    struct State {
        std::mutex mutex;
        cdp::IPcmSource* source{nullptr};
        unsigned rate{cdp::kDefaultPcmRate};
        unsigned latency{0};
        int opens{0};
        bool failed{false};
        bool refuse{false};

        // Demande `frames` trames et les ajoute à `out` ; false : sortie fermée
        bool pull(size_t frames, std::vector<float>& out) {
            std::lock_guard<std::mutex> lock(mutex);
            if (!source) {
                return false;
            }
            const size_t base = out.size();
            out.resize(base + frames * 2);
            source->render(out.data() + base, frames);
            return true;
        }
    };

    explicit OfflineOutput(std::shared_ptr<State> state) : state_(std::move(state)) {}
    ~OfflineOutput() override { close(); }

    bool open(cdp::IPcmSource& source, std::string& error) override {
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (state_->refuse) {
            error = "refusée";
            return false;
        }
        state_->source = &source;
        state_->failed = false;
        ++state_->opens;
        return true;
    }
    void close() override {
        std::lock_guard<std::mutex> lock(state_->mutex);
        state_->source = nullptr;
    }
    unsigned sampleRate() const override { return state_->rate; }
    unsigned latencyFrames() const override { return state_->latency; }
    bool failed() const override {
        std::lock_guard<std::mutex> lock(state_->mutex);
        return state_->failed;
    }
    std::string deviceName() const override { return "fichier"; }

private:
    std::shared_ptr<State> state_;
};

} // namespace cdpusb
