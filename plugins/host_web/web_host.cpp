// Hôte 2D (WebKitGTK sous Linux, WebView2 sous Windows) : fenêtre, page de
// l'appareil actif et bascule. Il ne contient aucune règle d'appareil (§8.4)
#include "plugins/common/host/appliance_web.h"
#include "plugins/common/host/source_switcher.h"
#include "plugins/common/ui_pack/messages.h"
#include "plugins/common/ui_support.h"
#include "plugins/common/web_core/json_args.h"
#include "plugins/player_champagne_web/cd_web_appliance.h"
#if CDP_HAS_RADIO
#include "plugins/radio_web/radio_web_appliance.h"
#endif
#ifndef CDP_HAS_USB
#define CDP_HAS_USB 0
#endif
#if CDP_HAS_USB
#include "plugins/usb_web/usb_web_appliance.h"
#endif

#include "core/platform.h"
#include "core/platform_paths.h"
#include "core/plugin_interface.h"
#include "src/runtime_log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr const char* kVersion = "3.0.0";

std::string environment(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool environmentFlag(const char* name) {
    const std::string value = environment(name);
    return !value.empty() && value != "0";
}

class WebInterfacePlugin : public IInterfacePlugin {
public:
    ~WebInterfacePlugin() override { shutdown(); }

    bool initialize(IPlayerEngine* engine) override {
        webRoot_ = cdpui::findResourceRoot("index.html");
        if (webRoot_.empty()) {
            runtime_log::errorf("[WebUI] web root not found (use --webroot <dir>)");
            std::fprintf(stderr, "[WebUI] dossier web introuvable (--webroot <dir>)\n");
            return false;
        }
        const auto requestSwitch = [this](const std::string& target) {
            std::lock_guard<std::mutex> lock(switchMutex_);
            switchTarget_ = target;
        };
        installWebMessages();
        cd_ = std::make_unique<cdpui::CdWebAppliance>(*engine);
        std::string error;
        if (!cd_->load(webRoot_, requestSwitch, error)) {
            runtime_log::errorf("[WebUI] %s", error.c_str());
            return false;
        }
        all_ = {cd_.get()};
#if CDP_HAS_RADIO
        const webradio::RadioSetup setup = webradio::loadRadioSetup(
            webRoot_, cdp::executableDir(), environment("CDPLAT_IN3D_RADIO_FACADE"),
            environment("CDPLAT_IN3D_RADIO_FINISH"));
        auto radio = std::make_unique<radio2d::RadioWebAppliance>(setup, requestSwitch);
        if (radio->valid()) {
            radio_ = std::move(radio);
            all_.push_back(radio_.get());
        }
#endif
#if CDP_HAS_USB
        {
            auto usb = std::make_unique<usb2d::UsbWebAppliance>(
                requestSwitch, "champagne",
                cdpui::readTextFile(webRoot_ / "assets" / "messages_decodeurs.json"));
            std::string usbError;
            if (usb->valid(usbError)) {
                usb_ = std::move(usb);
                all_.push_back(usb_.get());
            } else {
                runtime_log::errorf("[WebUI] lecteur USB : %s", usbError.c_str());
            }
        }
#endif
        if (!bridge_.create(CDP_WEBVIEW_DEVTOOLS_ENABLED != 0, "CDPlat-in3D", 1024, 600,
                            error)) {
            runtime_log::errorf("[WebUI] %s", error.c_str());
            std::fprintf(stderr, "[WebUI] %s\n", error.c_str());
            return false;
        }
        if (!bindFunctions()) {
            runtime_log::errorf("[WebUI] unable to bind JavaScript functions");
            return false;
        }
        // Les événements du moteur ne sont reçus qu'une fois l'interface prête
        cd_->connect();
        const std::string stateDir = environment("CDPLAT_IN3D_STATE_DIR");
        std::vector<cdphost::IAppliance*> appliances(all_.begin(), all_.end());
        switcher_ = std::make_unique<cdphost::SourceSwitcher>(
            appliances,
            (stateDir.empty() ? cdp::cacheDir() : cdp::pathFromUtf8(stateDir)) / "source.json",
            environment("CDPLAT_IN3D_SOURCE"));
        shown_ = index(switcher_->active());
        bridge_.navigateToFile(webRoot_ / all_[shown_]->page());
        if (environmentFlag("CDPLAT_IN3D_FULLSCREEN")) {
            bridge_.toggleFullscreen();
        }
        running_ = true;
        return true;
    }

    // Thread de mise à jour (hôte)
    void update(float) override {
        if (!running_) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        const bool resend = resend_.exchange(false);
        for (size_t i = 0; i < all_.size(); ++i) {
            all_[i]->update(now, bridge_, i == shown_, resend && i == shown_);
        }
        if (all_[shown_]->quitRequested()) {
            requestStop();
            return;
        }
        std::string target;
        {
            std::lock_guard<std::mutex> lock(switchMutex_);
            target.swap(switchTarget_);
        }
        if (!target.empty() && switcher_->requestSwitch(target)) {
            // En 2D, la nouvelle façade s'affiche aussitôt, sans animation
            switcher_->finishSwitch();
            shown_ = index(switcher_->active());
            bridge_.navigateLater(webRoot_ / all_[shown_]->page());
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
        if (cd_) {
            cd_->stop();
        }
        bridge_.destroy();
        switcher_.reset();
#if CDP_HAS_RADIO
        radio_.reset();
#endif
#if CDP_HAS_USB
        usb_.reset();   // enregistre la reprise
#endif
    }

    bool isRunning() const override { return running_; }
    const char* getName() const override { return "LCD Web Interface"; }
    const char* getVersion() const override { return kVersion; }

private:
    // L'hôte web ne lit pas le pack : les textes viennent de web/assets/messages/<langue>.json,
    // copiés par le build à partir de ui/messages/ (EF-TXT-09, EF-PCK-09)
    void installWebMessages() {
        std::vector<std::string> languages;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(webRoot_ / "assets" / "messages", ec)) {
            if (entry.path().extension() == ".json") {
                languages.push_back(entry.path().stem().string());
            }
        }
        const std::string language = cdpack::chooseLanguage(languages, "fr");
        const auto read = [&](const std::string& code) {
            return cdpui::readTextFile(webRoot_ / "assets" / "messages" / (code + ".json"));
        };
        cdpack::installMessageSource(cdpack::makeJsonMessages(read(language), read("fr")));
    }

    size_t index(const cdphost::IAppliance& appliance) const {
        for (size_t i = 0; i < all_.size(); ++i) {
            if (all_[i]->id() == appliance.id()) {
                return i;
            }
        }
        return 0;
    }

    // Appelées sur le thread graphique : elles ne font que déposer des entrées
    bool bindFunctions() {
        bool ok = true;
        for (cdphost::IApplianceWeb* appliance : all_) {
            ok = appliance->bind(bridge_) && ok;
        }
        ok = bridge_.bind("cdp_ready", [this](const std::string&) {
            resend_ = true;
            return std::string();
        }) && ok;
        ok = bridge_.bind("cdp_key", [this](const std::string& args) {
            const nlohmann::json event = cdpui::firstArgument(args);
            const std::string key = cdpui::textField(event, "key");
            const bool ctrl = cdpui::flagField(event, "ctrl");
            if (!ctrl && (key == "f" || key == "F")) {
                bridge_.toggleFullscreen();
            } else {
                all_[shown_]->key(key, ctrl, cdpui::flagField(event, "shift"));
            }
            return std::string();
        }) && ok;
        ok = bridge_.bind("cdp_log", [](const std::string& args) {
            const nlohmann::json message = cdpui::firstArgument(args);
            if (message.is_string()) {
                const std::string value = message.get<std::string>();
                runtime_log::errorf("[WebUI] %s", value.c_str());
                runtime_log::verboseEnvf("[WebUI] %s\n", value.c_str());
            }
            return std::string();
        }) && ok;
        return ok;
    }

    fs::path webRoot_;
    cdpui::WebBridge bridge_;
    // Déclarés après bridge_ : détruits avant lui
    std::unique_ptr<cdpui::CdWebAppliance> cd_;
#if CDP_HAS_RADIO
    std::unique_ptr<radio2d::RadioWebAppliance> radio_;
#endif
#if CDP_HAS_USB
    std::unique_ptr<usb2d::UsbWebAppliance> usb_;
#endif
    std::vector<cdphost::IApplianceWeb*> all_;
    std::unique_ptr<cdphost::SourceSwitcher> switcher_;
    std::atomic<size_t> shown_{0};
    std::atomic<bool> running_{false};
    std::atomic<bool> resend_{false};
    std::mutex switchMutex_;
    std::string switchTarget_;
};

} // namespace

DECLARE_PLUGIN(WebInterfacePlugin)
