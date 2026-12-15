#pragma once

// Le tuner dans l'interface 2D (issue #34) : même logique d'écran que l'hôte 3D (RadioUiController,
// RadioInteraction avec une projection directe), la façade étant composée à partir des images
// exportées par export_2d (TunerView). Aucun GPU.

#include "appliance2d.h"
#include "asset_set.h"
#include "tuner_view.h"

#include "radio/radio_setup.h"
#include "radio/surface/radio_interaction.h"
#include "radio/surface/radio_layout.h"
#include "radio/ui/radio_ui_controller.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace fb2d {

class RadioAppliance2d : public Appliance2d {
public:
    // `setup` : réglages du tuner (façade, finition, pays) ; `wake` : réveille la boucle de l'hôte
    RadioAppliance2d(webradio::RadioSetup setup, std::function<void()> wake);
    ~RadioAppliance2d() override;

    // Mise en page (pack d'interface) et images du dossier d'une définition ; false : `error`
    bool load(const std::filesystem::path& assetFolder, std::string& error);
    // Moteur à utiliser à la place du moteur réel (essais) ; avant connect()
    void useBackend(webradio::IRadioBackend& backend) { backend_ = &backend; }

    int width() const override { return assets_.width(); }
    int height() const override { return assets_.height(); }
    const AssetSet& assets() const { return assets_; }
    const TunerView& view() const { return tuner_; }
    const webradio::RadioView& state() const { return view_; }

    void connect(std::function<void(const std::string&)> requestSwitch) override;
    void disconnect() override;

    std::string id() const override { return "radio"; }
    bool isOn() const override;
    void activate() override;
    void activateIdle() override;
    void deactivate() override;

    void pointerDown(float x, float y) override;
    void pointerMove(float x, float y) override;
    void pointerUp(float x, float y) override;
    void pointerCancel() override;
    void wheel(float x, float y, int direction) override;
    void key(const std::string& name, bool ctrl) override;
    // Commande sous le point (essais, diagnostic)
    std::string commandAt(float x, float y) const;

    bool update(double nowMs) override;
    IRect render(Canvas& canvas, double nowMs) override;
    bool needsFrame() const override;
    bool quitRequested() const override;
    void invalidate() override { tuner_.invalidate(); }

private:
    cdp3d::Point toScene(float x, float y) const;
    void send(const radio3d::Inputs& inputs);

    webradio::RadioSetup setup_;
    std::function<void()> wake_;
    AssetSet assets_;
    radio3d::FacadeLayout layout_;
    TunerView tuner_;
    radio3d::FlatProjection projection_;
    std::unique_ptr<radio3d::RadioInteraction> interaction_;
    webradio::IRadioBackend* backend_{nullptr};
    std::unique_ptr<webradio::RadioEngine> engine_;
    std::unique_ptr<webradio::RadioUiController> controller_;
    webradio::RadioView view_;
    std::string signature_;
};

} // namespace fb2d
