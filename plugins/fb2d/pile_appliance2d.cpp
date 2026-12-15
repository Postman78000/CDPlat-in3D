#include "pile_appliance2d.h"

#include <algorithm>
#include <cmath>

namespace fb2d {

namespace {

// Scène de la pile : marge 30, trois fois « appareil 300 + pied 40 », marge 30 (1080 unités)
constexpr float kSceneWidth = 1920;
constexpr float kSceneHeight = 1080;
constexpr float kMargin = 30;
constexpr float kApplianceHeight = 300;
constexpr float kFootHeight = 40;
constexpr float kFootWidth = 100;
constexpr float kFootInset = 80;

constexpr uint8_t kGround[3] = {26, 26, 29};
constexpr uint8_t kFoot[3] = {12, 12, 13};

int rounded(float v) { return static_cast<int>(std::lround(v)); }

} // namespace

IRect StillAppliance2d::render(Canvas& canvas, double) {
    if (drawn_) {
        return {};
    }
    drawn_ = true;
    if (face_) {
        canvas.copy(*face_, 0, 0, canvas.bounds());
    }
    return canvas.bounds();
}

PileAppliance2d::PileAppliance2d(int width)
    : width_(width), height_(rounded(kSceneHeight * static_cast<float>(width) / kSceneWidth)),
      unit_(static_cast<float>(width) / kSceneWidth) {}

void PileAppliance2d::add(std::unique_ptr<Appliance2d> appliance) {
    Slot slot;
    const float step = kApplianceHeight + kFootHeight;
    const float top = kMargin + step * static_cast<float>(slots_.size());
    slot.rect = {0, rounded(top * unit_), appliance->width(), appliance->height()};
    slot.canvas.resize(appliance->width(), appliance->height());
    slot.app = std::move(appliance);
    slots_.push_back(std::move(slot));
}

IRect PileAppliance2d::slotRect(const std::string& id) const {
    for (const Slot& s : slots_) {
        if (s.app->id() == id) {
            return s.rect;
        }
    }
    return {};
}

Appliance2d* PileAppliance2d::appliance(const std::string& id) const {
    for (const Slot& s : slots_) {
        if (s.app->id() == id) {
            return s.app.get();
        }
    }
    return nullptr;
}

void PileAppliance2d::connect(std::function<void(const std::string&)> requestSwitch) {
    for (Slot& s : slots_) {
        s.app->connect([this, requestSwitch](const std::string& target) {
            // Touches CD, USB, tuner : l'appareil visé est affiché en marche, les autres s'arrêtent
            if (target == "cd" || target == "usb" || target == "radio") {
                switchTo(target);
            } else if (requestSwitch) {
                requestSwitch(target);
            }
        });
    }
}

void PileAppliance2d::disconnect() {
    for (Slot& s : slots_) {
        s.app->disconnect();
    }
}

void PileAppliance2d::switchTo(const std::string& target) {
    Appliance2d* wanted = appliance(target);
    if (!wanted || wanted->isOn()) {
        return;
    }
    for (Slot& s : slots_) {
        if (s.app.get() != wanted && s.app->isOn()) {
            s.app->deactivate();
        }
    }
    wanted->activateIdle();
}

bool PileAppliance2d::isOn() const {
    return std::any_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.app->isOn(); });
}

void PileAppliance2d::activate() {
    if (Appliance2d* cd = appliance("cd")) {
        cd->activate();
    }
}

void PileAppliance2d::deactivate() {
    for (Slot& s : slots_) {
        if (s.app->isOn()) {
            s.app->deactivate();
        }
    }
}

int PileAppliance2d::slotAt(float y) const {
    for (size_t i = 0; i < slots_.size(); ++i) {
        const IRect& r = slots_[i].rect;
        if (y >= static_cast<float>(r.y) && y < static_cast<float>(r.y + r.h)) {
            return static_cast<int>(i);
        }
    }
    return -1;   // pied, jeu entre deux appareils, marge : pas de destinataire
}

void PileAppliance2d::pointerDown(float x, float y) {
    held_ = slotAt(y);
    if (held_ >= 0) {
        const IRect& r = slots_[static_cast<size_t>(held_)].rect;
        slots_[static_cast<size_t>(held_)].app->pointerDown(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
    }
}

// Pendant un appui, tous les contacts suivants vont au même appareil, même hors de sa façade
void PileAppliance2d::pointerMove(float x, float y) {
    if (held_ >= 0) {
        const IRect& r = slots_[static_cast<size_t>(held_)].rect;
        slots_[static_cast<size_t>(held_)].app->pointerMove(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
    }
}

void PileAppliance2d::pointerUp(float x, float y) {
    if (held_ >= 0) {
        const IRect& r = slots_[static_cast<size_t>(held_)].rect;
        slots_[static_cast<size_t>(held_)].app->pointerUp(x - static_cast<float>(r.x), y - static_cast<float>(r.y));
        held_ = -1;
    }
}

void PileAppliance2d::pointerCancel() {
    if (held_ >= 0) {
        slots_[static_cast<size_t>(held_)].app->pointerCancel();
        held_ = -1;
    }
}

void PileAppliance2d::wheel(float x, float y, int direction) {
    const int i = slotAt(y);
    if (i >= 0) {
        const IRect& r = slots_[static_cast<size_t>(i)].rect;
        slots_[static_cast<size_t>(i)].app->wheel(x - static_cast<float>(r.x), y - static_cast<float>(r.y), direction);
    }
}

// Le clavier agit sur l'appareil en marche
void PileAppliance2d::key(const std::string& name, bool ctrl) {
    for (Slot& s : slots_) {
        if (s.app->isOn()) {
            s.app->key(name, ctrl);
            return;
        }
    }
}

bool PileAppliance2d::update(double nowMs) {
    bool changed = false;
    for (Slot& s : slots_) {
        changed = s.app->update(nowMs) || changed;
    }
    // Un seul appareil joue : le dernier mis en marche garde la sortie audio
    for (Slot& s : slots_) {
        const bool on = s.app->isOn();
        if (on && !s.wasOn) {
            for (Slot& other : slots_) {
                if (&other != &s && other.app->isOn()) {
                    other.app->deactivate();
                    other.wasOn = false;
                }
            }
        }
        s.wasOn = on;
    }
    return changed;
}

void PileAppliance2d::paintGround(Canvas& canvas, const IRect& area) const {
    canvas.fill(area, kGround[0], kGround[1], kGround[2]);
    const float step = kApplianceHeight + kFootHeight;
    for (size_t i = 0; i < slots_.size(); ++i) {
        const float footTop = kMargin + step * static_cast<float>(i) + kApplianceHeight;
        for (const float left : {kFootInset, kSceneWidth - kFootInset - kFootWidth}) {
            const IRect foot{rounded(left * unit_), rounded(footTop * unit_), rounded(kFootWidth * unit_),
                             rounded(kFootHeight * unit_)};
            const IRect part = foot.intersect(area);
            if (!part.empty()) {
                canvas.fill(part, kFoot[0], kFoot[1], kFoot[2]);
            }
        }
    }
}

void PileAppliance2d::invalidate() {
    fresh_ = true;
    for (Slot& s : slots_) {
        s.app->invalidate();
    }
}

IRect PileAppliance2d::render(Canvas& canvas, double nowMs) {
    IRect dirty;
    const bool full = fresh_;
    if (fresh_) {
        fresh_ = false;
        paintGround(canvas, canvas.bounds());
        dirty = canvas.bounds();
    }
    for (Slot& s : slots_) {
        IRect part = s.app->render(s.canvas, nowMs);
        if (full) {
            part = s.canvas.bounds();
        }
        if (part.empty()) {
            continue;
        }
        const IRect target{part.x + s.rect.x, part.y + s.rect.y, part.w, part.h};
        canvas.copy(s.canvas.image(), s.rect.x, s.rect.y, target);
        dirty = dirty.unite(target);
    }
    return dirty;
}

bool PileAppliance2d::needsFrame() const {
    return std::any_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.app->needsFrame(); });
}

bool PileAppliance2d::quitRequested() const {
    return std::any_of(slots_.begin(), slots_.end(), [](const Slot& s) { return s.app->quitRequested(); });
}

bool PileAppliance2d::background() {
    bool any = false;
    for (Slot& s : slots_) {
        any = s.app->background() || any;
    }
    return any;
}

} // namespace fb2d
