#pragma once

// Le lecteur de CD dans l'interface 2D (issue #34) : même logique d'écran que l'hôte 3D
// (UiController, Interaction, modèle de vue), mais la façade est composée à partir des images
// exportées par export_2d (CdView). Aucun GPU, aucune animation 3D.

#include "appliance2d.h"
#include "asset_set.h"
#include "canvas.h"
#include "cd_view.h"

#include "plugins/common/cover_art_service.h"
#include "core/interaction.h"
#include "core/plugin_interface.h"
#include "core/scene_config.h"
#include "core/view_state.h"
#include "plugins/common/host/appliance.h"
#include "plugins/player_champagne_web/layout_model.h"
#include "plugins/player_champagne_web/ui_controller.h"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace fb2d {

class CdAppliance2d : public Appliance2d {
public:
    // `wake` réveille la boucle de l'hôte, depuis tout thread
    CdAppliance2d(IPlayerEngine& engine, std::function<void()> wake);
    ~CdAppliance2d() override;

    // Mise en page (pack d'interface) et images du dossier d'une définition ; false : `error`
    bool load(const std::filesystem::path& assetFolder, std::string& error);
    // Branche la logique d'écran sur le moteur ; `requestSwitch` : bascule vers un autre appareil
    void connect(std::function<void(const std::string&)> requestSwitch) override;

    int width() const override { return assets_.width(); }
    int height() const override { return assets_.height(); }
    const AssetSet& assets() const { return assets_; }
    const CdView& view() const { return view_; }

    std::string id() const override { return "cd"; }
    bool isOn() const override;
    void activate() override;
    void deactivate() override;

    // Contacts, en pixels de l'image
    void pointerDown(float x, float y) override;
    void pointerMove(float x, float y) override;
    void pointerUp(float x, float y) override;
    void pointerCancel() override;
    void wheel(float x, float y, int direction) override;
    void key(const std::string& name, bool ctrl) override;
    // Commande sous le point (essais, diagnostic)
    std::string commandAt(float x, float y) const;

    // À appeler à chaque tour de boucle : avance la logique ; true si le modèle a changé
    bool update(double nowMs) override;
    // Redessine ce qui a changé dans `canvas` ; rend la zone modifiée
    IRect render(Canvas& canvas, double nowMs) override;
    // Une image doit être calculée sans événement (défilement du texte, voyant clignotant)
    bool needsFrame() const override;
    bool quitRequested() const override;
    void invalidate() override { view_.invalidate(); }
    // Arrête les services (pochettes) avant la destruction
    void disconnect() override;
    // Thread de mise à jour : relève le spectre ; true si de nouveaux niveaux sont prêts
    bool background() override;

private:
    cdp3d::Point toScene(float x, float y) const;
    void send(const std::vector<cdpui::UiInput>& inputs);

    IPlayerEngine& engine_;
    std::function<void()> wake_;
    cdpui::LayoutModel model_;
    cdp3d::SceneLayout layout_;
    cdp3d::Scene3dConfig config_;
    AssetSet assets_;
    CdView view_;
    cdp3d::Camera camera_;
    std::unique_ptr<cdpui::UiController> controller_;
    std::unique_ptr<cdp3d::Interaction> interaction_;
    cdp3d::ViewState state_;
    nlohmann::json lastModel_;

    // Déclaré après les autres services : détruit avant le contrôleur
    std::unique_ptr<cdpui::CoverArtService> cover_;
    Image pendingCover_;
    bool coverChanged_{false};

    std::mutex sharedMutex_;
    std::vector<int> spectrum_;
    std::vector<int> shownSpectrum_;
    std::atomic<bool> powered_{false};
    std::chrono::steady_clock::time_point lastSpectrum_{};
};

} // namespace fb2d
