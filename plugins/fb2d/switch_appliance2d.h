#pragma once

// Mode un appareil à la fois (écrans 4/3, 5/3, petits ou en portrait, issue #34) : les trois appareils
// sont chargés et un seul est affiché. Les touches CD, USB et tuner changent d'appareil avec la même
// règle que l'hôte 3D (cdphost::SourceSwitcher), sans animation.

#include "appliance2d.h"

#include "plugins/common/host/source_switcher.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fb2d {

class SwitchAppliance2d : public Appliance2d {
public:
    // `stateFile` : dernière source, comme l'hôte 3D (vide : non enregistrée) ; `initial` : appareil
    // affiché au départ (le premier ajouté par défaut)
    explicit SwitchAppliance2d(std::filesystem::path stateFile = {}, std::string initial = {});

    // Avant connect()
    void add(std::unique_ptr<Appliance2d> appliance);
    bool empty() const { return slots_.empty(); }

    Appliance2d* appliance(const std::string& id) const;
    Appliance2d& shown() const;

    // Taille de la plus grande image ; les plus petites sont centrées sur fond noir
    int width() const override { return width_; }
    int height() const override { return height_; }
    void connect(std::function<void(const std::string&)> requestSwitch) override;
    void disconnect() override;

    std::string id() const override { return shown().id(); }
    bool isOn() const override;
    void activate() override { shown().activate(); }
    void activateIdle() override { shown().activateIdle(); }
    void deactivate() override;

    void pointerDown(float x, float y) override;
    void pointerMove(float x, float y) override;
    void pointerUp(float x, float y) override;
    void pointerCancel() override;
    void wheel(float x, float y, int direction) override;
    void key(const std::string& name, bool ctrl) override;

    bool update(double nowMs) override;
    IRect render(Canvas& canvas, double nowMs) override;
    bool needsFrame() const override { return shown().needsFrame(); }
    bool quitRequested() const override;
    bool background() override;
    void invalidate() override;

private:
    struct Slot {
        std::unique_ptr<Appliance2d> app;
        Canvas canvas;
    };

    void switchTo(const std::string& target);
    // Coin de l'image de l'appareil affiché dans celle de l'hôte
    IRect placed() const;
    size_t shownIndex() const;

    std::filesystem::path stateFile_;
    std::string initial_;
    std::vector<Slot> slots_;
    std::unique_ptr<cdphost::SourceSwitcher> switcher_;
    // Bascule demandée depuis un appareil, faite après son avancement (jamais pendant son propre appel)
    std::string pending_;
    int width_{0};
    int height_{0};
    bool fresh_{true};
    bool down_{false};
};

} // namespace fb2d
