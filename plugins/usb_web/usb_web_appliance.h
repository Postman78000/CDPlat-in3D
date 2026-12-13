#pragma once

// Le lecteur USB dans l'hôte 2D

#include "usb_web_model.h"
#include "plugins/common/host/appliance_web.h"
#include "usb/ui/usb_setup.h"

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace usb2d {

class UsbWebAppliance : public cdphost::IApplianceWeb {
public:
    // `requestSwitch` reçoit « cd » ou « radio »
    UsbWebAppliance(std::function<void(const std::string&)> requestSwitch,
                    const std::string& finish = "champagne", const std::string& decoderMessages = {});
    ~UsbWebAppliance() override;
    // false : mise en page illisible ou base inutilisable ; `error` en donne la cause
    bool valid(std::string& error) const;

    std::string id() const override { return "usb"; }
    bool isOn() const override { return runtime_ && runtime_->controller().isOn(); }
    void activate() override { runtime_->controller().powerOn(true); }
    // Lecture arrêtée, reprise enregistrée et sortie audio libérée
    void deactivate() override { runtime_->controller().powerOff(); }
    std::string page() const override { return "usb.html"; }
    bool bind(cdpui::WebBridge& bridge) override;
    void update(std::chrono::steady_clock::time_point now, cdpui::WebBridge& bridge, bool shown,
                bool resend) override;
    void key(const std::string& name, bool ctrl, bool shift) override;
    bool quitRequested() const override { return runtime_->controller().quitRequested(); }

private:
    usbsurf::FacadeLayout layout_;
    std::string layoutError_;
    std::string runtimeError_;
    std::unique_ptr<cdpusb::UsbRuntime> runtime_;
    std::unique_ptr<UsbWebModel> model_;
    cdpusb::UsbView view_;
    std::string lastState_;
    uint64_t coverRevision_{~0ull};
    // Pochettes du carrousel (issue #25), encodées pour la page qui les demande par
    // cdp_usb_getArt : la page n'en reçoit pas dans chaque état
    struct EncodedArt {
        uint64_t revision{0};
        std::string json;
    };
    std::mutex artMutex_;
    std::map<std::string, EncodedArt> art_;
    std::chrono::steady_clock::time_point lastPush_{};
};

} // namespace usb2d
