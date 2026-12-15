#pragma once

// Façade 2D du tuner (issue #34) : compose, à partir des images exportées par export_2d, ce que le
// modèle de vue du tuner demande, et ne redessine que les zones qui ont changé. Mêmes règles de texte
// que la façade 3D (lcdContent, matrice de points). Aucune animation 3D.
//
// Ordre de composition, le même que la vérification de l'outil d'export : fond, mise sous tension,
// touches, volume, aiguilles (VU-mètres, cadran), texte de l'afficheur, cellules allumées.

#include "asset_set.h"
#include "canvas.h"

#include "radio/surface/lcd_content.h"
#include "radio/surface/radio_layout.h"
#include "radio/ui/radio_view.h"

#include "gles_core/surface.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fb2d {

class TunerView {
public:
    // `layout` : mise en page de la façade, la même que celle de l'export (positions du texte)
    bool load(const AssetSet& assets, const radio3d::FacadeLayout& layout, std::string& error);

    // Le prochain update() redessine tout
    void invalidate() { drawn_.valid = false; }

    // Redessine ce qui a changé depuis le dernier appel et rend la zone modifiée (vide : rien)
    IRect update(Canvas& canvas, const webradio::RadioView& view, double nowMs);

    // Une image doit encore être calculée sans qu'aucun événement n'arrive : texte qui défile,
    // aiguilles, spectre, voyant qui clignote
    bool needsFrame(const webradio::RadioView& view) const;

    // Rectangle (en pixels) d'une touche, pour les essais et les zones tactiles
    IRect buttonRect(const std::string& name) const;

private:
    struct Button {
        std::string name;
        IRect rect;
        std::map<std::string, std::string> files;   // état -> fichier
    };
    struct NeedleImage {
        double value{0};
        std::string file;
        IRect rect;
    };
    struct Needle {
        std::string name;
        bool vu{false};
        bool right{false};
        std::vector<NeedleImage> images;
        IRect box;   // zone de toutes les images
    };
    struct CellSet {
        std::string name;
        bool spectrum{false};      // sinon : colonnes allumées selon la qualité de réception
        IRect rect;
        std::string litFile;
        std::vector<std::vector<IRect>> columns;   // colonne -> cellules de haut en bas
    };
    struct Slot {
        IRect rect;
        std::string key;
        cdp3d::Surface surface;
    };
    struct Scroll {
        std::string text;
        double since{0};
        double elapsed(const std::string& value, double nowMs);
    };
    struct Drawn {
        bool valid{false};
        bool power{false};
        int popup{-1};
        std::vector<std::string> buttons;
        int volume{-1};
        std::vector<int> needles;                 // image affichée de chaque aiguille
        std::vector<std::string> lines;            // contenu de chaque ligne de texte
        std::vector<std::vector<int>> cells;       // cellules allumées par colonne et par ensemble
    };
    struct LineSpec {
        std::string text;        // ASCII de la matrice de points
        cdp3d::Rect area;        // en unités de scène
        float pitch{0};
        float x{0};              // décalage dans la zone
        float opacity{1};
    };

    std::string buttonState(const webradio::RadioView& view, const std::string& name) const;
    int popupIndex(const webradio::RadioView& view) const;
    int needleIndex(const Needle& needle, const webradio::RadioView& view) const;
    std::vector<LineSpec> lineSpecs(const webradio::RadioView& view, double nowMs, bool& moving);
    std::vector<std::vector<int>> cellLevels(const webradio::RadioView& view, double nowMs);
    void repaint(Canvas& canvas, const IRect& area, const Drawn& now);
    std::shared_ptr<const Image> piece(const std::string& file) const { return assets_->image(file); }

    const AssetSet* assets_{nullptr};
    radio3d::FacadeLayout layout_;
    float scale_{1};

    std::shared_ptr<const Image> background_, powered_;
    IRect poweredBox_;
    std::vector<Button> buttons_;
    std::vector<std::string> volumeFiles_;      // indice = volume / 10
    IRect volumeRect_;
    std::vector<Needle> needles_;
    std::vector<CellSet> cells_;
    std::vector<std::string> popupFiles_;       // pays, recherche, décodeur

    static constexpr int kLines = 7;
    Slot slots_[kLines];
    Scroll nameScroll_, titleScroll_;
    std::vector<std::vector<float>> shown_;     // niveaux affichés (chute du spectre)
    double levelsAt_{0};
    bool moving_{false};
    Drawn drawn_;
};

} // namespace fb2d
