#pragma once

// Le lecteur USB dans l'interface 2D (issue #34) : même logique d'écran que l'hôte 3D (UsbController
// et UsbInteraction avec une projection directe), la façade étant composée à partir des images
// exportées par export_2d (UsbFace). Aucun GPU. L'animation d'insertion de la clé et le carrousel des
// pochettes ne sont pas repris.

#include "appliance2d.h"
#include "asset_set.h"
#include "folder_browser.h"
#include "usb_face.h"

#include "usb/surface/usb_interaction.h"
#include "usb/ui/usb_setup.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace fb2d {

class UsbAppliance2d : public Appliance2d {
public:
    // `wake` : réveille la boucle de l'hôte, depuis tout fil
    explicit UsbAppliance2d(std::function<void()> wake, std::string decoderMessages = {});
    ~UsbAppliance2d() override;

    // Mise en page et images du dossier d'une définition ; false : `error`
    bool load(const std::filesystem::path& assetFolder, std::string& error);

    int width() const override { return assets_.width(); }
    int height() const override { return assets_.height(); }
    const AssetSet& assets() const { return assets_; }
    const UsbFace& face() const { return face_; }
    const cdpusb::UsbView& state() const { return view_; }

    // Crée les services (base, moteur audio, surveillance des clés) ; false : `error`
    bool start(std::function<void(const std::string&)> requestSwitch, std::string& error);
    void connect(std::function<void(const std::string&)> requestSwitch) override;
    void disconnect() override;

    std::string id() const override { return "usb"; }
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
    std::string commandAt(float x, float y) const;
    // Rectangle, en pixels de l'image, de la touche de cette commande d'après la mise en page (vide : aucune)
    IRect commandRect(const std::string& command) const;

    bool update(double nowMs) override;
    IRect render(Canvas& canvas, double nowMs) override;
    bool needsFrame() const override;
    bool quitRequested() const override;
    void invalidate() override { face_.invalidate(); }

private:
    usbsurf::Point toScene(float x, float y) const;
    void send(const usbsurf::Inputs& inputs);

    // Explorateur de dossiers ouvert : les touches et l'afficheur lui sont réservés
    bool browsing() const { return browser_ && browser_->active(); }
    bool browserCommand(const std::string& command);
    usbsurf::LcdFrame browserFrame() const;

    FolderBrowser* browser_{nullptr};   // appartient au runtime
    std::string held_;                  // commande enfoncée pendant l'explorateur
    unsigned browserRevision_{0};
    std::function<void()> wake_;
    std::string decoderMessages_;
    AssetSet assets_;
    usbsurf::FacadeLayout layout_;
    UsbFace face_;
    usbsurf::FlatProjection projection_;
    std::unique_ptr<usbsurf::UsbInteraction> interaction_;
    std::unique_ptr<cdpusb::UsbRuntime> runtime_;
    cdpusb::UsbView view_;
    std::string signature_;
};

} // namespace fb2d
