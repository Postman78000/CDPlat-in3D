// Plugin factice : valide le chargement dynamique et le contrat plugin
#include "core/plugin_interface.h"

#include <iostream>

namespace {
class FakePlugin : public IInterfacePlugin {
public:
    bool initialize(IPlayerEngine* engine) override {
        engine->setEventCallback([this](const PlayerEvent&) { ++events_; });
        return true;
    }
    void shutdown() override {
        std::cout << "[FakePlugin] frames=" << frames_ << " events=" << events_ << std::endl;
    }
    void update(float) override { ++frames_; }
    bool isRunning() const override { return true; }
    const char* getName() const override { return "Fake plugin"; }
    const char* getVersion() const override { return "1.0"; }

private:
    int frames_{0};
    int events_{0};
};
}

DECLARE_PLUGIN(FakePlugin)
