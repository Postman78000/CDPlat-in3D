#include "usb_appliance2d.h"

#include "plugins/common/gles_core/cd_tab.h"
#include "plugins/common/ui_pack/ui_pack.h"
#include "src/runtime_log.h"

#include "usb/messages/messages.h"

#include <chrono>
#include <cmath>

namespace fb2d {

UsbAppliance2d::UsbAppliance2d(std::function<void()> wake, std::string decoderMessages)
    : wake_(std::move(wake)), decoderMessages_(std::move(decoderMessages)) {}

UsbAppliance2d::~UsbAppliance2d() { disconnect(); }

void UsbAppliance2d::disconnect() {
    if (browser_) {
        browser_->shutdown();   // libère le fil du sélecteur avant que le contrôleur ne l'attende
    }
    runtime_.reset();
    browser_ = nullptr;
}   // enregistre la reprise tant que le moteur existe

bool UsbAppliance2d::load(const std::filesystem::path& assetFolder, std::string& error) {
    if (!assets_.load(assetFolder, error)) {
        return false;
    }
    // Même mise en page que l'export : compact, ou portrait à trois onglets, puis étendue à la scène
    const bool compact = assets_.compact();
    const bool portrait = assets_.portrait();
    const std::string& builtIn = compact    ? usbsurf::builtInCompactLayoutJson()
                                 : portrait ? usbsurf::builtInPortraitLayoutJson()
                                            : usbsurf::builtInLayoutJson();
    std::string source = portrait || compact ? builtIn : cdpack::sharedText("appareils/usb/standard.json");
    if (source.empty()) {
        source = builtIn;
    }
    if (portrait) {
        source = cdp3d::withCdTab(source, false, 0).dump();
    }
    if (!usbsurf::parseFacadeLayout(source, layout_, error) && !usbsurf::parseFacadeLayout(builtIn, layout_, error)) {
        return false;
    }
    if (!compact && assets_.sceneWidth() > 0 && assets_.sceneHeight() > 0) {
        layout_.fitTo({assets_.sceneWidth(), assets_.sceneHeight()});
    }
    if (!face_.load(assets_, layout_, error)) {
        return false;
    }
    interaction_ = std::make_unique<usbsurf::UsbInteraction>(layout_);
    return true;
}

bool UsbAppliance2d::start(std::function<void(const std::string&)> requestSwitch, std::string& error) {
    runtime_ = cdpusb::UsbRuntime::create(error, decoderMessages_);
    if (!runtime_) {
        return false;
    }
    for (const std::string& warning : runtime_->warnings()) {
        runtime_log::warningf("[USB] %s", warning.c_str());
    }
    cdpusb::UsbHooks hooks;
    hooks.switchTo = std::move(requestSwitch);
    hooks.wake = wake_;
    auto browser = std::make_unique<FolderBrowser>();
    browser_ = browser.get();
    runtime_->setFolderPicker(std::move(browser));
    runtime_->followAlbumGenre();
    runtime_->start(std::move(hooks));
    update(0);
    return true;
}

void UsbAppliance2d::connect(std::function<void(const std::string&)> requestSwitch) {
    std::string error;
    if (!start(std::move(requestSwitch), error)) {
        runtime_log::errorf("[FB2D] lecteur USB indisponible : %s", error.c_str());
    }
}

bool UsbAppliance2d::isOn() const { return runtime_ && runtime_->controller().isOn(); }

void UsbAppliance2d::activate() {
    if (runtime_) {
        runtime_->controller().powerOn(true);
    }
}

// Mise sous tension par un choix d'appareil : aucune proposition de reprise, rien ne démarre
void UsbAppliance2d::activateIdle() {
    if (runtime_) {
        runtime_->controller().powerOn(false);
    }
}

void UsbAppliance2d::deactivate() {
    if (!runtime_) {
        return;
    }
    usbsurf::Inputs dropped;   // l'extinction annule de toute façon l'appui en cours
    interaction_->pointerCancel(dropped);
    runtime_->controller().powerOff();
}

usbsurf::Point UsbAppliance2d::toScene(float x, float y) const {
    const float scale = assets_.scale() > 0 ? assets_.scale() : 1.0f;
    return {x / scale, y / scale};
}

void UsbAppliance2d::send(const usbsurf::Inputs& inputs) {
    if (!runtime_) {
        return;
    }
    for (const cdpusb::UsbInput& input : inputs) {
        runtime_->controller().enqueueInput(input);
    }
    if (!inputs.empty() && wake_) {
        wake_();
    }
}

std::string UsbAppliance2d::commandAt(float x, float y) const {
    return interaction_->hitTest(toScene(x, y), view_, projection_);
}

IRect UsbAppliance2d::commandRect(const std::string& command) const {
    const float scale = assets_.scale();
    for (const usbsurf::Element& e : layout_.elements) {
        if (e.command == command && (e.kind == usbsurf::Kind::Key || e.kind == usbsurf::Kind::ModeKey)) {
            return {static_cast<int>(std::lround(e.rect.x * scale)), static_cast<int>(std::lround(e.rect.y * scale)),
                    static_cast<int>(std::lround(e.rect.w * scale)), static_cast<int>(std::lround(e.rect.h * scale))};
        }
    }
    return {};
}

bool UsbAppliance2d::browserCommand(const std::string& command) {
    if (command == "previous") {
        browser_->move(-1);
    } else if (command == "next") {
        browser_->move(1);
    } else if (command == "play") {
        browser_->enter();
    } else if (command == "stop") {
        browser_->up();
    } else if (command == "source") {
        browser_->choose();
    } else if (command == "power") {
        browser_->cancel();
    } else {
        return false;
    }
    return true;
}

void UsbAppliance2d::pointerDown(float x, float y) {
    if (browsing()) {
        const usbsurf::Point p = toScene(x, y);
        held_ = interaction_->hitTest(p, view_, projection_);
        if (held_ == "lcd") {
            // Un toucher sur une ligne : la sélectionnée s'ouvre, une suivante devient la sélection
            const int row = interaction_->lcdRow(p);
            if (row == 0) {
                browser_->enter();
            } else if (row > 0) {
                browser_->move(row);
            }
            held_.clear();
        }
        return;
    }
    usbsurf::Inputs out;
    interaction_->pointerDown(toScene(x, y), view_, projection_, out);
    send(out);
}

void UsbAppliance2d::pointerMove(float x, float y) {
    if (browsing()) {
        return;
    }
    usbsurf::Inputs out;
    interaction_->pointerMove(toScene(x, y), view_, projection_, out);
    send(out);
}

void UsbAppliance2d::pointerUp(float x, float y) {
    if (browsing()) {
        const std::string held = std::move(held_);
        held_.clear();
        if (!held.empty() && held == interaction_->hitTest(toScene(x, y), view_, projection_)) {
            browserCommand(held);
        }
        return;
    }
    usbsurf::Inputs out;
    interaction_->pointerUp(toScene(x, y), view_, projection_, out);
    send(out);
}

void UsbAppliance2d::pointerCancel() {
    held_.clear();
    usbsurf::Inputs out;
    interaction_->pointerCancel(out);
    send(out);
}

void UsbAppliance2d::wheel(float x, float y, int direction) {
    if (browsing()) {
        browser_->move(direction);
        return;
    }
    usbsurf::Inputs out;
    interaction_->wheel(toScene(x, y), direction, view_, projection_, out);
    send(out);
}

void UsbAppliance2d::key(const std::string& name, bool ctrl) {
    if (browsing() && browserCommand(name)) {
        return;
    }
    if (runtime_) {
        runtime_->controller().enqueueInput({cdpusb::UsbInput::Type::Key, name, 0, ctrl, false});
    }
}

bool UsbAppliance2d::update(double) {
    if (!runtime_) {
        return false;
    }
    runtime_->controller().tick(std::chrono::steady_clock::now());
    view_ = runtime_->controller().view();
    // Les valeurs animées en continu (spectre, temps) relèvent de needsFrame()
    cdpusb::UsbView still = view_;
    still.spectrum.clear();
    still.position = std::floor(still.position);
    std::string signature = still.toJson().dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    signature += std::to_string(interaction_->sliderHeld());
    if (browser_) {
        signature += '|' + std::to_string(browser_->revision()) + (browser_->active() ? 'a' : 'i');
    }
    const bool changed = signature != signature_;
    signature_ = std::move(signature);
    return changed;
}

usbsurf::LcdFrame UsbAppliance2d::browserFrame() const {
    usbsurf::LcdFrame frame;
    frame.lit = true;
    // La fin du chemin : c'est le dossier où l'on est qui compte
    std::string where = usbsurf::lcdText(browser_->current().generic_string());
    constexpr size_t kVisible = 24;
    if (where.size() > kVisible) {
        where = ".." + where.substr(where.size() - kVisible + 2);
    }
    frame.stateLeft = where;
    const std::vector<std::string> entries = browser_->entries();
    const int selected = browser_->selected();
    if (entries.empty()) {
        frame.text = cdpusb::message("selecteur.vide");
    } else {
        frame.text = entries[static_cast<size_t>(selected)];
        frame.framed = true;
        frame.scrolls = true;
        for (size_t i = static_cast<size_t>(selected) + 1; i < entries.size(); ++i) {
            frame.list.push_back(entries[i]);
        }
        frame.bottomRight = std::to_string(selected + 1) + "/" + std::to_string(entries.size());
    }
    frame.bottomLeft = cdpusb::message("selecteur.aide");
    return frame;
}

IRect UsbAppliance2d::render(Canvas& canvas, double nowMs) {
    if (browsing()) {
        const usbsurf::LcdFrame frame = browserFrame();
        return face_.update(canvas, view_, nowMs, &frame);
    }
    return face_.update(canvas, view_, nowMs);
}

bool UsbAppliance2d::needsFrame() const { return face_.needsFrame(view_); }

bool UsbAppliance2d::quitRequested() const { return runtime_ && runtime_->controller().quitRequested(); }

} // namespace fb2d
