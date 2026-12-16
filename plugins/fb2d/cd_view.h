#pragma once

// Façade 2D du lecteur de CD (issue #34) : compose, à partir des images exportées par export_2d, ce
// que le modèle de vue demande (touches, volume, afficheur, analyseur, fenêtres), et ne redessine
// que les zones qui ont changé. Aucune animation 3D : chaque changement d'état remplace une image.
//
// Ordre de composition, le même que la vérification de l'outil d'export : fond, mise sous tension
// (afficheur allumé), touches dans l'ordre de la mise en page, volume, texte, cellules du spectre.

#include "asset_set.h"
#include "canvas.h"

#include "core/popup_layout.h"
#include "core/scene_config.h"
#include "core/view_state.h"
#include "gles_core/surface.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fb2d {

class CdView {
public:
    // `layout` : mise en page de l'application (positions du texte, rangées de l'analyseur) ;
    // `decayMs` : chute du spectre (config.equalizerDecayMs)
    bool load(const AssetSet& assets, const cdp3d::SceneLayout& layout, float decayMs,
              std::string& error);

    // Le prochain update() redessine tout
    void invalidate() { drawn_.valid = false; }

    // Redessine ce qui a changé depuis le dernier appel et rend la zone modifiée (vide : rien).
    // `pressed` : touche enfoncée (Interaction::pressed). `spectrum` : rangées allumées par colonne.
    IRect update(Canvas& canvas, const cdp3d::ViewState& view, const std::string& pressed,
                 const std::vector<int>& spectrum, double nowMs);

    // Une image doit encore être calculée sans qu'aucun événement n'arrive : texte qui défile,
    // voyant qui clignote
    bool needsFrame(const cdp3d::ViewState& view) const;

    // Rectangle (en pixels) d'une touche, pour les essais et les zones tactiles
    IRect buttonRect(const std::string& name) const;

    // Pochette : image à la taille de coverRect() (vide : aucune pochette)
    IRect coverRect() const { return coverRect_; }
    void setCover(Image cover);

private:
    struct Button {
        std::string name;
        IRect rect;
        std::map<std::string, std::string> files;   // état -> fichier
    };
    struct Cell {
        IRect rect;
    };
    struct Drawn {
        bool valid{false};
        bool power{false};
        int popup{-1};
        std::vector<std::string> buttons;
        int volume{-1};
        std::string lineOne, lineTwo;
        std::vector<int> levels;
        bool lcd{false};
        bool eq{false};
        int cover{0};   // 0 : aucune ; sinon numéro de la pochette affichée
        std::string popupText;   // contenu écrit dans la fenêtre ouverte
    };
    struct Scroll {
        std::string text;
        double since{-1};
        long long ticks(const std::string& value, double nowMs, double tickMs);
    };

    std::string buttonState(const cdp3d::ViewState& view, const std::string& name,
                            const std::string& pressed, double nowMs) const;
    int popupIndex(const cdp3d::ViewState& view) const;
    void repaint(Canvas& canvas, const IRect& area, const Drawn& now);
    void renderLines(const cdp3d::ViewState& view, double nowMs, Drawn& now);
    std::vector<int> shownLevels(const std::vector<int>& spectrum, double nowMs);
    // Texte de la fenêtre ouverte (liste Bluetooth, chiffres du code, télécommande), aux mêmes
    // positions et avec la même matrice de points que la façade 3D
    void renderPopup(const cdp3d::ViewState& view, double nowMs, Drawn& now);
    IRect popupRect(int popup) const;
    std::shared_ptr<const Image> piece(const std::string& file) const { return assets_->image(file); }

    const AssetSet* assets_{nullptr};
    cdp3d::SceneLayout layout_;
    float decayMs_{0};
    float scale_{1};
    int rows_{9};

    std::shared_ptr<const Image> background_, powered_;
    IRect poweredBox_;
    std::vector<Button> buttons_;
    std::vector<std::string> volumeFiles_;      // indice = volume / 10
    IRect volumeRect_;
    std::vector<std::string> popupFiles_;       // bluetooth, pin, ir
    IRect equalizerRect_;
    std::string litFile_;
    std::vector<std::vector<IRect>> columns_;   // colonne -> cellules de haut en bas
    IRect coverRect_;                            // zone de l'image, dans le cadre de la pochette
    Image cover_;
    int coverVersion_{0};
    cdp3d::Rect popupPanels_[3];

    // Texte
    // Un morceau de texte ou de surlignage d'une fenêtre, à sa place dans l'image
    struct Piece {
        IRect rect;
        cdp3d::Surface surface;
    };
    std::vector<Piece> popupPieces_;
    std::string popupKey_;
    Scroll popupScroll_;
    cdp3d::Surface surfaces_[2];
    std::string surfaceKeys_[2];
    IRect lineRects_[2];
    Scroll scroll_;
    std::vector<float> shown_;
    std::vector<int> lastSpectrum_;
    double levelsAt_{0};
    Drawn drawn_;
};

} // namespace fb2d
