#include "usb_web_appliance.h"

#include "plugins/common/web_core/json_args.h"
#include "src/runtime_log.h"
#include "usb/ui/blank_cd.h"

namespace usb2d {

namespace {

// Cadence maximale des envois à la page : spectre et temps compris
constexpr auto kPushInterval = std::chrono::milliseconds(33);

std::string base64(const std::vector<uint8_t>& data) {
    static const char* alphabet =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        const uint32_t a = data[i];
        const uint32_t b = i + 1 < data.size() ? data[i + 1] : 0;
        const uint32_t c = i + 2 < data.size() ? data[i + 2] : 0;
        const uint32_t n = (a << 16) | (b << 8) | c;
        out += alphabet[(n >> 18) & 63];
        out += alphabet[(n >> 12) & 63];
        out += i + 1 < data.size() ? alphabet[(n >> 6) & 63] : '=';
        out += i + 2 < data.size() ? alphabet[n & 63] : '=';
    }
    return out;
}

std::string imageJson(const cdpusb::CoverImage& image) {
    return cdpui::dumpJson({{"width", image.width}, {"height", image.height}, {"rgba", base64(image.rgba)}});
}

} // namespace

UsbWebAppliance::UsbWebAppliance(std::function<void(const std::string&)> requestSwitch,
                                 const std::string& finish, const std::string& decoderMessages) {
    if (!usbsurf::parseFacadeLayout(usbsurf::builtInLayoutJson(), layout_, layoutError_)) {
        return;
    }
    model_ = std::make_unique<UsbWebModel>(layout_, finish);
    runtime_ = cdpusb::UsbRuntime::create(runtimeError_, decoderMessages);
    if (!runtime_) {
        return;
    }
    for (const std::string& warning : runtime_->warnings()) {
        runtime_log::warningf("[USB] %s", warning.c_str());
    }
    cdpusb::UsbHooks hooks;
    hooks.switchTo = std::move(requestSwitch);
    runtime_->start(std::move(hooks));
    view_ = runtime_->controller().view();
}

UsbWebAppliance::~UsbWebAppliance() {
    runtime_.reset();   // enregistre la reprise tant que le moteur existe
}

bool UsbWebAppliance::valid(std::string& error) const {
    error = layoutError_.empty() ? runtimeError_ : layoutError_;
    return runtime_ != nullptr && model_ != nullptr;
}

bool UsbWebAppliance::bind(cdpui::WebBridge& bridge) {
    bool ok = bridge.bind("cdp_usb_getLayout", [layout = model_->layoutJson()](
                                                   const std::string&) { return layout; });
    ok = bridge.bind("cdp_usb_pointer", [this](const std::string& args) {
        const nlohmann::json event = cdpui::firstArgument(args);
        model_->pointer(cdpui::textField(event, "phase"),
                        static_cast<float>(cdpui::numberField(event, "x")),
                        static_cast<float>(cdpui::numberField(event, "y")));
        return std::string();
    }) && ok;
    // Carrousel plein écran : zone visible de la fenêtre, en coordonnées de la scène
    ok = bridge.bind("cdp_usb_setArea", [this](const std::string& args) {
        const nlohmann::json area = cdpui::firstArgument(args);
        model_->setArea(static_cast<float>(cdpui::numberField(area, "x")),
                        static_cast<float>(cdpui::numberField(area, "y")),
                        static_cast<float>(cdpui::numberField(area, "w")),
                        static_cast<float>(cdpui::numberField(area, "h")));
        return std::string();
    }) && ok;
    // Carrousel : l'image de remplacement (une seule), puis la pochette d'un album visible
    ok = bridge.bind("cdp_usb_getBlankCd", [](const std::string&) {
        static const std::string json = imageJson(*cdpusb::blankCdImage());
        return json;
    }) && ok;
    ok = bridge.bind("cdp_usb_getArt", [this](const std::string& args) {
        const nlohmann::json first = cdpui::firstArgument(args);
        const std::string key = first.is_string() ? first.get<std::string>() : std::string();
        std::lock_guard<std::mutex> lock(artMutex_);
        const auto it = art_.find(key);
        return it == art_.end() ? std::string("null") : it->second.json;
    }) && ok;
    ok = bridge.bind("cdp_usb_wheel", [this](const std::string& args) {
        const nlohmann::json event = cdpui::firstArgument(args);
        model_->wheel(static_cast<float>(cdpui::numberField(event, "x")),
                      static_cast<float>(cdpui::numberField(event, "y")),
                      static_cast<int>(cdpui::numberField(event, "direction")));
        return std::string();
    }) && ok;
    return ok;
}

void UsbWebAppliance::key(const std::string& name, bool ctrl, bool shift) {
    runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, name, 0, ctrl, shift});
}

void UsbWebAppliance::update(std::chrono::steady_clock::time_point now, cdpui::WebBridge& bridge,
                             bool shown, bool resend) {
    model_->process(view_, [this](const cdpusb::UsbInput& input) {
        runtime_->controller().enqueueInput(input);
    });
    runtime_->controller().tick(now);
    view_ = runtime_->controller().view();
    {
        // Pochettes visibles du carrousel : encodées une fois par révision
        std::lock_guard<std::mutex> lock(artMutex_);
        std::map<std::string, EncodedArt> kept;
        for (const cdpusb::CarouselItemView& item : view_.carousel.items) {
            if (!item.art) {
                continue;
            }
            auto it = art_.find(item.albumKey);
            if (it != art_.end() && it->second.revision == item.artRevision) {
                kept[item.albumKey] = std::move(it->second);
            } else {
                kept[item.albumKey] = {item.artRevision, imageJson(*item.art)};
            }
        }
        art_.swap(kept);
    }
    if (!shown || (!resend && now - lastPush_ < kPushInterval)) {
        return;
    }
    // La pochette voyage à part : elle ne change qu'avec l'album
    if (resend || view_.coverRevision != coverRevision_) {
        coverRevision_ = view_.coverRevision;
        if (view_.cover && view_.cover->width > 0 && view_.cover->height > 0) {
            bridge.pushCover(cdpui::dumpJson({{"width", view_.cover->width},
                                              {"height", view_.cover->height},
                                              {"rgba", base64(view_.cover->rgba)}}));
        } else {
            bridge.pushCover("null");
        }
    }
    std::string state = cdpui::dumpJson(model_->state(view_));
    if (resend || state != lastState_) {
        lastState_ = state;
        lastPush_ = now;
        bridge.pushState(std::move(state));
    }
}

} // namespace usb2d
