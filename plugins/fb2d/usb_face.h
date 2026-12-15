#pragma once

// Façade 2D du lecteur USB (issue #34) : compose, à partir des images exportées par export_2d, ce que le
// modèle de vue du lecteur demande (touches, volume, texte de l'afficheur en matrice de points avec les
// mêmes règles que la 3D — usbsurf::lcdFrame —, spectre, barres, pochette, voyant et nom de la clé), et
// ne redessine que les zones qui ont changé.

#include "asset_set.h"
#include "canvas.h"

#include "usb/surface/usb_layout.h"
#include "usb/surface/usb_lcd.h"
#include "usb/ui/usb_view.h"

#include "gles_core/surface.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace fb2d {

class UsbFace {
public:
    bool load(const AssetSet& assets, const usbsurf::FacadeLayout& layout, std::string& error);

    void invalidate() { drawn_.valid = false; }
    // `frame` : contenu de l'afficheur imposé par l'hôte (explorateur de dossiers) à la place de celui du modèle
    IRect update(Canvas& canvas, const cdpusb::UsbView& view, double nowMs, const usbsurf::LcdFrame* frame = nullptr);
    // Une image doit encore être calculée sans événement (texte qui défile, spectre, voyant, barre)
    bool needsFrame(const cdpusb::UsbView& view) const;
    IRect buttonRect(const std::string& name) const;
    IRect coverRect() const { return coverRect_; }

private:
    struct Button {
        std::string name;
        IRect rect;
        std::map<std::string, std::string> files;
    };
    struct CellSet {
        IRect rect;
        std::string litFile;
        std::vector<std::vector<IRect>> columns;
    };
    // Une zone de texte ou de dessin de l'afficheur, refaite quand son contenu change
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
    // Une ligne à dessiner : texte ASCII de la matrice de points, zone en unités de scène
    struct LineSpec {
        std::string text;
        cdp3d::Rect area;
        float pitch{0};
        float x{0};
        float opacity{1};
        bool error{false};
    };
    // Rectangle plein (surbrillance, barres), en unités de scène relatives à `area`
    struct BoxSpec {
        cdp3d::Rect area;
        std::vector<std::pair<cdp3d::Rect, float>> fills;   // rectangle (relatif) et opacité
        std::string key;
        bool error{false};
    };
    static constexpr int kText = 0, kState = 1, kRight = 2, kBottomLeft = 3, kBottomRight = 4, kList = 5,
                         kListCount = 8, kKeyName = kList + kListCount, kLines = kKeyName + 1;
    static constexpr int kHighlight = 0, kBar = 1, kLed = 2, kBoxes = 3;

    std::string buttonState(const cdpusb::UsbView& view, const std::string& name) const;
    void lineSpecs(const cdpusb::UsbView& view, const usbsurf::LcdFrame& frame, double nowMs,
                   std::vector<LineSpec>& lines, std::vector<BoxSpec>& boxes, bool& moving);
    std::vector<int> spectrumLevels(const cdpusb::UsbView& view, bool shown, double nowMs);
    void prepareCover(const cdpusb::UsbView& view);
    void repaint(Canvas& canvas, const IRect& area);
    std::shared_ptr<const Image> piece(const std::string& file) const { return assets_->image(file); }

    const AssetSet* assets_{nullptr};
    usbsurf::FacadeLayout layout_;
    float scale_{1};
    std::shared_ptr<const Image> background_, powered_;
    IRect poweredBox_;
    std::vector<Button> buttons_;
    std::vector<std::string> volumeFiles_;
    IRect volumeRect_;
    CellSet cells_;
    IRect coverRect_;
    Image cover_;
    uint64_t coverRevision_{~0ull};

    Slot lines_[kLines];
    Slot boxes_[kBoxes];
    Scroll textScroll_;
    std::vector<float> shown_;
    double levelsAt_{0};
    bool moving_{false};

    struct Drawn {
        bool valid{false};
        bool power{false};
        std::vector<std::string> buttons;
        int volume{-1};
        std::vector<std::string> lines;
        std::vector<std::string> boxes;
        std::vector<int> levels;
        bool cover{false};
    } drawn_;
    Drawn now_;
    bool coverChanged_{false};
    IRect previousLine_[kLines];
    IRect previousBox_[kBoxes];
    bool litFileEmpty() const { return cells_.litFile.empty(); }
};

} // namespace fb2d
