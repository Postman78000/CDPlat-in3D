#pragma once

// Fenêtre de l'égaliseur graphique (31 curseurs), tenue par l'hôte : elle se pose au-dessus de
// l'appareil affiché et reprend ses couleurs d'afficheur. Les contacts, le clavier et la molette
// lui sont tous confiés tant qu'elle est ouverte. Les réglages vont à core/equalizer.h, pour le seul
// appareil affiché

#include "core/equalizer.h"

#include "camera.h"
#include "gfx.h"
#include "painter.h"
#include "surface.h"
#include "types.h"

#include <glm/glm.hpp>

#include <array>
#include <string>
#include <vector>

namespace cdp3d {

class EqOverlay {
public:
    bool create(std::string& error);
    void destroy();

    // `ink` : couleur de l'afficheur de l'appareil, 0..1 ; relit les réglages enregistrés
    void open(glm::vec3 ink, cdp::EqDevice device);
    void close();
    bool isOpen() const { return open_; }
    // true : une image est à redessiner (message qui s'efface, par exemple)
    bool update(double nowMs);

    // Positions en coordonnées de scène ; true : le contact a été absorbé
    bool pointerDown(Point at);
    bool pointerMove(Point at);
    bool pointerUp(Point at);
    void pointerCancel();
    bool wheel(Point at, int direction);
    bool key(const std::string& name);

    void render(const Viewport& viewport, SceneFormat format);

    enum Button { Flat, Enable, Styles, Load, Save, Close, ButtonCount };
    // Géométrie, publique pour les tests : tout est relatif au rectangle de la fenêtre
    struct Layout {
        Rect panel;
        Rect title;
        Rect sliders;          // zone visible des 31 curseurs, échelle des dB exclue
        float content{0};      // largeur totale des 31 colonnes ; plus que sliders.w : défilement
        float scroll{0};       // décalage horizontal courant des colonnes
        Rect strip;            // bande de défilement sous les curseurs (portrait) ; w nulle : absente
        Rect scale;            // échelle des dB, à gauche
        std::array<Rect, ButtonCount> buttons;   // plat, actif, styles, lecture, enregistrer, fermer
        Rect styleList;        // liste des styles de musique (sur les curseurs) ; ouverte par « Styles »
    };
    static Layout layoutFor(SceneFormat format);
    static float maxScroll(const Layout& layout);
    static bool scrolls(const Layout& layout) { return layout.content > layout.sliders.w + 0.5f; }
    // Rectangle d'une ligne de la liste des styles
    static Rect styleRow(const Layout& layout, int style);
    static int styleAt(const Layout& layout, Point at);
    // Rectangle de la colonne d'une bande ; piste : partie où glisse le curseur
    static Rect column(const Layout& layout, int band);
    static Rect track(const Layout& layout, int band);
    static float gainAt(const Layout& layout, float y);
    // -1 : aucune bande ; ButtonCount+... : voir hit()
    static int bandAt(const Layout& layout, Point at);
    static int buttonAt(const Layout& layout, Point at);

private:
    void paint(Surface& surface, const Layout& layout);
    void setBand(int band, float db);
    void showFocus();
    void press(int button);
    void say(const std::string& text);

    bool open_{false};
    cdp::EqDevice device_{cdp::EqDevice::Cd};
    glm::vec3 ink_{0.3f, 0.6f, 1.0f};
    Layout layout_{};
    SceneFormat format_{};
    int dragBand_{-1};
    int focus_{15};
    int pressedButton_{-1};
    bool dragging_{false};
    bool styleListOpen_{false};
    bool scrolling_{false};      // doigt sur la bande de défilement
    float scrollStartX_{0};
    float scrollStart_{0};
    float scroll_{0};            // décalage horizontal des colonnes (portrait)
    bool changed_{false};
    std::string message_;
    double messageUntil_{0};
    double now_{0};
    bool needsFrame_{false};

    Program program_;
    Mesh quad_;
    Texture white_;
    Label label_;
    std::vector<unsigned char> fontData_;
    TrueTypeFont font_;
    bool ready_{false};
    bool program_created_{false};
};

} // namespace cdp3d
