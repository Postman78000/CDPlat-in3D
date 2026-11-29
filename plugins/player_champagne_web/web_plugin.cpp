// Plugin d'interface WebView (WebKitGTK sous Linux, WebView2 sous Windows)
#include "cover_art_service.h"
#include "layout_model.h"
#include "ui_controller.h"
#include "web_bridge.h"

#include "../../core/platform.h"
#include "../../core/platform_paths.h"
#include "../../core/plugin_interface.h"
#include "../../src/runtime_log.h"

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

constexpr const char* kVersion = "3.0.0";
constexpr auto kSpectrumInterval = std::chrono::milliseconds(50);

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool environmentFlag(const char* name) {
    const std::string value = environment(name);
    return !value.empty() && value != "0";
}

std::string readFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream content;
    content << in.rdbuf();
    return content.str();
}

// --webroot (INTERFACE_LCD_WEBROOT), sinon les emplacements standard
fs::path findWebRoot() {
    std::vector<fs::path> candidates;
    const std::string requested = environment("INTERFACE_LCD_WEBROOT");
    if (!requested.empty()) {
        candidates.push_back(cdp::pathFromUtf8(requested));
    } else {
        candidates = cdp::webRootCandidates();
    }
    for (const fs::path& candidate : candidates) {
        std::error_code ec;
        if (fs::exists(candidate / "index.html", ec)) {
            return candidate;
        }
    }
    return fs::path();
}

std::string dump(const json& value) {
    return value.dump(-1, ' ', false, json::error_handler_t::replace);
}

// Premier argument d'un appel JavaScript
json firstArgument(const std::string& argsJson) {
    const json args = json::parse(argsJson, nullptr, false);
    return (args.is_array() && !args.empty()) ? args.front() : json();
}

std::string text(const json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_string()) {
            return it->get<std::string>();
        }
    }
    return std::string();
}

int number(const json& node, const char* key) {
    if (node.is_object()) {
        const auto it = node.find(key);
        if (it != node.end() && it->is_number_integer()) {
            return it->get<int>();
        }
    }
    return 0;
}

std::string preferredOutputDevice() {
    std::ifstream in(cdp::cacheFile("preferred_devices.json"), std::ios::binary);
    if (!in.is_open()) {
        return std::string();
    }
    return text(json::parse(in, nullptr, false), "output");
}

bool saveInputPin(const std::string& pin) {
    std::ofstream out(cdp::cacheFile("input_pairing_pin.txt"), std::ios::trunc);
    out << pin;
    return out.good();
}

class WebInterfacePlugin : public IInterfacePlugin {
public:
    ~WebInterfacePlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        engine_ = engine;

        const fs::path webRoot = findWebRoot();
        if (webRoot.empty()) {
            runtime_log::errorf("[WebUI] web root not found (use --webroot <dir>)");
            std::fprintf(stderr, "[WebUI] dossier web introuvable (--webroot <dir>)\n");
            return false;
        }
        const std::string layoutText = readFile(webRoot / "assets" / "ressources.json");
        cdpui::LayoutModel layout;
        const json layoutJson = json::parse(layoutText, nullptr, false);
        if (!cdpui::LayoutModel::parse(layoutText, layout) || !layoutJson.is_object()) {
            runtime_log::errorf("[WebUI] invalid assets/ressources.json");
            return false;
        }

        cover_ = std::make_unique<cdpui::CoverArtService>([this](const std::string& uri) {
            const std::string value = uri.empty() ? "null" : dump(json(uri));
            {
                std::lock_guard<std::mutex> lock(coverMutex_);
                coverJson_ = value;
            }
            bridge_.pushCover(value);
        });

        cdpui::UiHooks hooks;
        hooks.savePin = saveInputPin;
        hooks.preferredBluetoothAddress = preferredOutputDevice;
        hooks.requestCover = [this](const std::string& id, const std::string& artist,
                                    const std::string& album) { cover_->request(id, artist, album); };
        hooks.clearCover = [this] { cover_->clear(); };
        hooks.log = [](const std::string& message) {
            runtime_log::errorf("[WebUI] %s", message.c_str());
        };

        const int columns = layout.equalizerColumns;
        const int rows = layout.equalizerRows;
        const bool stereo = layout.equalizerStereo;
        controller_ = std::make_unique<cdpui::UiController>(
            *engine_, std::move(layout), std::move(hooks),
            environmentFlag("INTERFACE_LCD_VERBOSE"));

        engine_->configureSpectrum(columns, stereo, rows);
        engine_->setEventCallback([this](const PlayerEvent& event) {
            controller_->enqueueEvent(event);
        });

        std::string error;
        const bool devTools = CDP_WEBVIEW_DEVTOOLS_ENABLED != 0;
        if (!bridge_.create(devTools, "Interface LCD", 1024, 600, error)) {
            runtime_log::errorf("[WebUI] %s", error.c_str());
            std::fprintf(stderr, "[WebUI] %s\n", error.c_str());
            return false;
        }

        const std::string layoutReply = dump({{"layout", layoutJson},
                                              {"assetsBase", "assets/"},
                                              {"version", kVersion}});
        if (!bindFunctions(layoutReply)) {
            runtime_log::errorf("[WebUI] unable to bind JavaScript functions");
            return false;
        }
        bridge_.navigateToFile(webRoot / "index.html");
        if (environmentFlag("INTERFACE_LCD_FULLSCREEN")) {
            bridge_.toggleFullscreen();
        }
        running_ = true;
        return true;
    }

    // Thread de mise à jour (hôte)
    void update(float) override {
        if (!running_ || !controller_) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        controller_->tick(now);
        if (controller_->quitRequested()) {
            requestStop();
            return;
        }

        const bool resend = resend_.exchange(false);
        const json viewModel = controller_->viewModel();
        std::string state = dump(viewModel);
        if (resend || state != lastState_) {
            lastState_ = state;
            bridge_.pushState(std::move(state));
        }
        if (resend) {
            std::string cover;
            {
                std::lock_guard<std::mutex> lock(coverMutex_);
                cover = coverJson_;
            }
            bridge_.pushCover(cover);
        }
        if (viewModel["power"].get<bool>() && now - lastSpectrum_ >= kSpectrumInterval) {
            lastSpectrum_ = now;
            bridge_.pushSpectrum(dump(json(engine_->getSpectrumLevels())));
        }
    }

    bool wantsMainThread() const override { return true; }

    int runMainThread() override {
        bridge_.run();
        running_ = false;
        return 0;
    }

    void requestStop() override { bridge_.stop(); }

    // Thread principal, après l'arrêt du thread de mise à jour
    void shutdown() override {
        running_ = false;
        if (cover_) {
            cover_->stop();
        }
        bridge_.destroy();
    }

    bool isRunning() const override { return running_; }
    const char* getName() const override { return "LCD Web Interface"; }
    const char* getVersion() const override { return kVersion; }

private:
    // Appelées sur le thread graphique : elles ne font que déposer des entrées
    bool bindFunctions(const std::string& layoutReply) {
        using cdpui::UiInput;
        using Type = UiInput::Type;
        bool ok = bridge_.bind("cdp_getLayout",
                               [layoutReply](const std::string&) { return layoutReply; });

        ok = bridge_.bind("cdp_ready", [this](const std::string&) {
            resend_ = true;
            return std::string();
        }) && ok;

        ok = bridge_.bind("cdp_pointer", [this](const std::string& args) {
            const json event = firstArgument(args);
            const std::string phase = text(event, "phase");
            const Type type = phase == "down" ? Type::PointerDown
                              : phase == "up" ? Type::PointerUp
                                              : Type::PointerCancel;
            controller_->enqueueInput(UiInput{type, text(event, "target"), 0, false});
            return std::string();
        }) && ok;

        ok = bridge_.bind("cdp_popup", [this](const std::string& args) {
            const json event = firstArgument(args);
            const std::string popup = text(event, "popup");
            const std::string action = text(event, "action");
            if (popup == "bt" && action == "select") {
                controller_->enqueueInput(UiInput{Type::BtSelect, "", number(event, "index"), false});
            } else if (popup == "bt" && action == "scroll") {
                controller_->enqueueInput(UiInput{Type::BtScroll, "", number(event, "delta"), false});
            } else if (popup == "pin") {
                controller_->enqueueInput(UiInput{Type::PinKey, text(event, "key"), 0, false});
            } else if (popup == "ir") {
                controller_->enqueueInput(UiInput{
                    action == "validate" ? Type::IrValidate : Type::IrCancel, "", 0, false});
            }
            return std::string();
        }) && ok;

        ok = bridge_.bind("cdp_key", [this](const std::string& args) {
            const json event = firstArgument(args);
            const std::string key = text(event, "key");
            const bool ctrl = event.is_object() && event.value("ctrl", false);
            if (!ctrl && (key == "f" || key == "F")) {
                bridge_.toggleFullscreen();
            } else {
                controller_->enqueueInput(UiInput{Type::Key, key, 0, ctrl});
            }
            return std::string();
        }) && ok;

        ok = bridge_.bind("cdp_log", [](const std::string& args) {
            const json message = firstArgument(args);
            if (message.is_string()) {
                const std::string value = message.get<std::string>();
                runtime_log::errorf("[WebUI] %s", value.c_str());
                runtime_log::verboseEnvf("[WebUI] %s\n", value.c_str());
            }
            return std::string();
        }) && ok;
        return ok;
    }

    IPlayerEngine* engine_{nullptr};
    std::unique_ptr<cdpui::UiController> controller_;
    cdpui::WebBridge bridge_;
    // Déclaré après bridge_ : détruit avant lui
    std::unique_ptr<cdpui::CoverArtService> cover_;
    std::mutex coverMutex_;
    std::string coverJson_{"null"};
    std::atomic<bool> running_{false};
    std::atomic<bool> resend_{false};
    std::string lastState_;
    std::chrono::steady_clock::time_point lastSpectrum_{};
};

} // namespace

DECLARE_PLUGIN(WebInterfacePlugin)
