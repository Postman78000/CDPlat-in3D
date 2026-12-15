#pragma once

// Mode pile en 2D (issue #34, cahier « Format compact et mode pile ») : sur un écran large en paysage,
// les trois appareils compacts (1920 x 300 unités) sont affichés ensemble, superposés sur leurs pieds
// dans une scène de 1920 x 1080 unités. Chaque appareil dessine dans sa propre toile ; la pile les
// assemble, route les contacts vers l'appareil touché et n'en laisse qu'un en marche (une seule
// sortie audio).

#include "appliance2d.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace fb2d {

// Appareil sans logique (en attendant le lecteur USB 2D) : sa façade éteinte, sans réaction
class StillAppliance2d : public Appliance2d {
public:
    StillAppliance2d(std::string id, int width, int height, std::shared_ptr<const Image> face)
        : id_(std::move(id)), width_(width), height_(height), face_(std::move(face)) {}
    int width() const override { return width_; }
    int height() const override { return height_; }
    void connect(std::function<void(const std::string&)>) override {}
    std::string id() const override { return id_; }
    bool isOn() const override { return false; }
    void activate() override {}
    void deactivate() override {}
    void pointerDown(float, float) override {}
    void pointerMove(float, float) override {}
    void pointerUp(float, float) override {}
    void pointerCancel() override {}
    void wheel(float, float, int) override {}
    void key(const std::string&, bool) override {}
    bool update(double) override { return false; }
    IRect render(Canvas& canvas, double) override;
    bool needsFrame() const override { return false; }
    bool quitRequested() const override { return false; }
    void invalidate() override { drawn_ = false; }

private:
    std::string id_;
    int width_, height_;
    std::shared_ptr<const Image> face_;
    bool drawn_{false};
};

class PileAppliance2d : public Appliance2d {
public:
    // `width` : largeur de l'image de chaque appareil (la scène de 1920 unités y tient exactement)
    explicit PileAppliance2d(int width);

    // De haut en bas : USB, tuner, lecteur de CD (ordre de la pile 3D, renversé)
    void add(std::unique_ptr<Appliance2d> appliance);

    // Rectangle d'un appareil dans la pile (essais) ; vide si absent
    IRect slotRect(const std::string& id) const;
    Appliance2d* appliance(const std::string& id) const;

    int width() const override { return width_; }
    int height() const override { return height_; }
    void connect(std::function<void(const std::string&)> requestSwitch) override;
    void disconnect() override;

    std::string id() const override { return "pile"; }
    bool isOn() const override;
    // Marche : le lecteur de CD (premier appareil au démarrage en mode pile)
    void activate() override;
    void deactivate() override;

    void pointerDown(float x, float y) override;
    void pointerMove(float x, float y) override;
    void pointerUp(float x, float y) override;
    void pointerCancel() override;
    void wheel(float x, float y, int direction) override;
    void key(const std::string& name, bool ctrl) override;

    bool update(double nowMs) override;
    IRect render(Canvas& canvas, double nowMs) override;
    bool needsFrame() const override;
    bool quitRequested() const override;
    bool background() override;
    void invalidate() override;

private:
    struct Slot {
        std::unique_ptr<Appliance2d> app;
        IRect rect;          // dans la pile
        Canvas canvas;       // image de l'appareil
        bool wasOn{false};
    };
    int slotAt(float y) const;
    void switchTo(const std::string& target);
    void paintGround(Canvas& canvas, const IRect& area) const;

    int width_;
    int height_;
    float unit_;
    std::vector<Slot> slots_;
    int held_{-1};
    bool fresh_{true};
};

} // namespace fb2d
