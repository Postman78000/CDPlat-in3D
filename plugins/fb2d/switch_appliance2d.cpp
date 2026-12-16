#include "switch_appliance2d.h"

#include <algorithm>

namespace fb2d {

SwitchAppliance2d::SwitchAppliance2d(std::filesystem::path stateFile, std::string initial)
    : stateFile_(std::move(stateFile)), initial_(std::move(initial)) {}

void SwitchAppliance2d::add(std::unique_ptr<Appliance2d> appliance) {
    Slot slot;
    width_ = std::max(width_, appliance->width());
    height_ = std::max(height_, appliance->height());
    slot.canvas.resize(appliance->width(), appliance->height());
    slot.app = std::move(appliance);
    slots_.push_back(std::move(slot));

    std::vector<cdphost::IAppliance*> all;
    for (Slot& s : slots_) {
        all.push_back(s.app.get());
    }
    switcher_ = std::make_unique<cdphost::SourceSwitcher>(all, stateFile_, initial_);
}

size_t SwitchAppliance2d::shownIndex() const {
    const cdphost::IAppliance* active = &switcher_->active();
    for (size_t i = 0; i < slots_.size(); ++i) {
        if (slots_[i].app.get() == active) {
            return i;
        }
    }
    return 0;
}

Appliance2d& SwitchAppliance2d::shown() const { return *slots_[shownIndex()].app; }

Appliance2d* SwitchAppliance2d::appliance(const std::string& id) const {
    for (const Slot& s : slots_) {
        if (s.app->id() == id) {
            return s.app.get();
        }
    }
    return nullptr;
}

void SwitchAppliance2d::connect(std::function<void(const std::string&)> requestSwitch) {
    for (Slot& s : slots_) {
        s.app->connect([this, requestSwitch](const std::string& target) {
            if (target == "cd" || target == "usb" || target == "radio") {
                pending_ = target;
            } else if (requestSwitch) {
                requestSwitch(target);
            }
        });
    }
}

void SwitchAppliance2d::disconnect() {
    for (Slot& s : slots_) {
        s.app->disconnect();
    }
}

void SwitchAppliance2d::switchTo(const std::string& target) {
    if (!appliance(target)) {
        return;
    }
    Appliance2d& from = shown();
    if (from.isOn()) {
        if (target == from.id()) {
            return;
        }
        from.pointerCancel();
        if (switcher_->requestSwitch(target)) {
            switcher_->finishSwitch();   // éteint l'appareil quitté et met l'autre en marche
        }
    } else {
        // Appareil affiché éteint : le choix affiche l'autre, mis sous tension sans lecture
        if (target != from.id()) {
            from.pointerCancel();
            switcher_->select(target);
        }
        if (!shown().isOn()) {
            shown().activateIdle();
        }
    }
    if (&shown() != &from) {
        down_ = false;
        fresh_ = true;
        shown().invalidate();
    }
}

bool SwitchAppliance2d::isOn() const {
    return std::any_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.app->isOn(); });
}

void SwitchAppliance2d::deactivate() {
    for (Slot& s : slots_) {
        if (s.app->isOn()) {
            s.app->deactivate();
        }
    }
}

IRect SwitchAppliance2d::placed() const {
    const Appliance2d& app = shown();
    return {(width_ - app.width()) / 2, (height_ - app.height()) / 2, app.width(), app.height()};
}

void SwitchAppliance2d::pointerDown(float x, float y) {
    const IRect r = placed();
    down_ = true;
    shown().pointerDown(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
}

void SwitchAppliance2d::pointerMove(float x, float y) {
    const IRect r = placed();
    shown().pointerMove(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
}

// Un relâchement dont l'appui a été fait sur l'appareil précédent n'est pas transmis
void SwitchAppliance2d::pointerUp(float x, float y) {
    if (!down_) {
        return;
    }
    down_ = false;
    const IRect r = placed();
    shown().pointerUp(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
}

void SwitchAppliance2d::pointerCancel() {
    down_ = false;
    shown().pointerCancel();
}

void SwitchAppliance2d::wheel(float x, float y, int direction) {
    const IRect r = placed();
    shown().wheel(x - static_cast<float>(r.x), y - static_cast<float>(r.y), direction);
}

void SwitchAppliance2d::key(const std::string& name, bool ctrl) { shown().key(name, ctrl); }

bool SwitchAppliance2d::update(double nowMs) {
    // Les appareils masqués avancent aussi : fin d'arrêt, enregistrement de l'état
    bool changed = false;
    for (Slot& s : slots_) {
        const bool moved = s.app->update(nowMs);
        changed = changed || (moved && s.app.get() == &shown());
    }
    if (!pending_.empty()) {
        const std::string target = std::move(pending_);
        pending_.clear();
        switchTo(target);
        shown().update(nowMs);
        changed = true;
    }
    return changed;
}

IRect SwitchAppliance2d::render(Canvas& canvas, double nowMs) {
    Slot& slot = slots_[shownIndex()];
    const IRect target = placed();
    IRect part = slot.app->render(slot.canvas, nowMs);
    IRect dirty;
    if (fresh_) {
        fresh_ = false;
        canvas.fill(canvas.bounds(), 0, 0, 0);
        part = slot.canvas.bounds();
        dirty = canvas.bounds();
    }
    if (!part.empty()) {
        const IRect area{part.x + target.x, part.y + target.y, part.w, part.h};
        canvas.copy(slot.canvas.image(), target.x, target.y, area);
        dirty = dirty.unite(area);
    }
    return dirty;
}

bool SwitchAppliance2d::quitRequested() const {
    return std::any_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.app->quitRequested(); });
}

bool SwitchAppliance2d::background() {
    bool any = false;
    for (Slot& s : slots_) {
        any = (s.app->background() && s.app.get() == &shown()) || any;
    }
    return any;
}

void SwitchAppliance2d::invalidate() {
    fresh_ = true;
    for (Slot& s : slots_) {
        s.app->invalidate();
    }
}

} // namespace fb2d
