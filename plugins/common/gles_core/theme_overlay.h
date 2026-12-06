#pragma once

// Écran Paramètres, rubrique Design (cahier §D) : liste des thèmes du pack avec une vignette
// d'aperçu, appliqués dès qu'on les touche. Tenu par l'hôte comme la fenêtre de l'égaliseur : il
// se pose au-dessus de l'appareil, reçoit les contacts tant qu'il est ouvert, et le bouton Retour
// d'Android (ou n'importe quelle touche, sous Windows) le referme. Le choix, la mémorisation et le
// repli sur « classique » sont ceux de theme.h ; cette classe ne fait que les montrer.

#include "camera.h"
#include "gfx.h"
#include "painter.h"
#include "surface.h"
#include "theme.h"
#include "types.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace cdp3d {

class ThemeOverlay {
public:
    bool create(std::string& error);
    // Libère le programme, la texture blanche et l'étiquette : à appeler avant la destruction du
    // contexte graphique et à la perte du contexte (create() les refait)
    void destroy();

    void open();
    void close();
    bool isOpen() const { return open_; }

    // Appelé, depuis pointerUp, avec l'identifiant du thème touché : l'hôte l'applique (changement
    // de thème, reconstruction des appareils) hors de la boucle des contacts
    std::function<void(const std::string&)> onSelect;

    bool pointerDown(Point at);
    bool pointerMove(Point at);
    bool pointerUp(Point at);
    void pointerCancel();
    bool key(const std::string& name);   // toute touche referme l'écran

    void render(const Viewport& viewport, SceneFormat format);
    // Pastille « Paramètres » discrète dans le coin ; vrai si le contact l'a touchée
    void renderBadge(const Viewport& viewport, SceneFormat format);
    static Rect badgeRect(SceneFormat format);
    static bool badgeHit(SceneFormat format, Point at) { return badgeRect(format).contains(at); }

    struct Layout {
        Rect panel, title, section, close;
        std::vector<Rect> rows;     // une ligne par thème
    };
    static Layout layoutFor(SceneFormat format, size_t themeCount);
    // Ligne touchée, ou -1
    static int rowAt(const Layout& layout, Point at);

private:
    void paint(Surface& surface, const Layout& layout);
    void ensureLabel(const Viewport& viewport, const std::string& key, float w, float h,
                     Label& label, const std::function<void(Surface&)>& draw);
    void drawQuad(const Viewport& viewport, SceneFormat format, const Rect& r, const Texture& texture,
                  glm::vec4 tint, float opacity);

    bool open_{false};
    Layout layout_{};
    SceneFormat format_{};
    int pressedRow_{-1};
    bool pressedClose_{false};

    Program program_;
    Mesh quad_;
    Texture white_;
    Label label_;
    Label badge_;
    std::vector<unsigned char> fontData_;
    TrueTypeFont font_;
    bool ready_{false};
    bool program_created_{false};
};

} // namespace cdp3d
