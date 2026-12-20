#pragma once

// Dessine un style avec l'état d'un appareil, et traduit les contacts en commandes du contrat

#include "node.h"
#include "style/contrat/contract.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cdpstyle {

class View {
public:
    explicit View(const Style& style, std::string language = "fr")
        : style_(style), language_(std::move(language)) {}

    // Taille de l'écran : choisit paysage ou portrait et l'échelle
    void resize(int width, int height);
    void render(Canvas& canvas, const ScreenState& state);
    bool touches(float x, float y);     // une touche ou un réglage est sous ce point
    void setDisc(bool present) { disc_ = present; }   // faux : la touche « CD » disparaît
    // Faux : pas d'analyseur de spectre, la pochette passe en fond de l'afficheur
    void setSpectrum(bool shown) { spectrum_ = shown; invalidate(); }
    void setTime(double seconds) { time_ = seconds; }   // horloge des animations
    bool animating() const { return animating_; }       // le dernier dessin bouge avec le temps
    // Ne redessine que ce qui a changé depuis le dernier appel, sur la même toile, et rend les
    // zones modifiées. Tout est redessiné après resize() ou invalidate()
    std::vector<IRect> update(Canvas& canvas, const ScreenState& state);
    void invalidate() { drawn_.clear(); }

    // Contacts, en pixels de l'écran, d'après le dernier rendu
    std::vector<Command> press(float x, float y);
    std::vector<Command> move(float x, float y);
    std::vector<Command> release(float x, float y);

    // Texte d'un gabarit ; vide si un champ obligatoire manque
    std::string format(const std::string& pattern, const ScreenState& state) const;

private:
    struct Zone {
        const Node* node;
        Box box;            // en pixels de l'écran
        int value;
        std::string command;
        std::string text;   // caractère d'une touche de clavier
    };

    bool visible(const Node& node, const ScreenState& state) const;
    bool matches(const std::string& condition, const ScreenState& state) const;
    float preferred(const Node& node, const ScreenState& state, bool horizontal) const;
    void compose(Canvas& canvas, const ScreenState& state);
    IRect ripple(Canvas& canvas, std::vector<SavedPixel>* under);
    void paint(Canvas& canvas, const Node& node, Box box, const ScreenState& state, bool active);
    void children(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active);
    void leaf(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active);
    void list(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void window(Canvas& canvas, const ScreenState& state);
    Color coverTint(const Picture& cover);
    void levelBar(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void waveform(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void dial(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void eye(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void steps(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void weave(Canvas& canvas, const Node& node, const Box& screen);
    void needle(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    void backdrop(Canvas& canvas, const Node& node, const Box& screen, const Picture& cover);
    void drawMatrix(Canvas& canvas, const TextStyle& style, const std::string& text, const Box& box,
                    Align align);
    void coversBody(Canvas& canvas, const ScreenState& state, const Box& area);
    static int gridRows(const Node& node, float height);
    void grid(Canvas& canvas, const Node& node, const Box& box, const std::vector<ListItem>& items);
    void equalizerBody(Canvas& canvas, const ScreenState& state, const Box& area);
    void label(Canvas& canvas, const std::string& text, const Box& box, float size, Color color, Align align);
    void key(Canvas& canvas, const Box& box, const std::string& text, const std::string& command, int value,
             const std::string& typed);
    void arrow(Canvas& canvas, const Box& box, bool up, int value);
    void eye(Canvas& canvas, const Box& box, bool open);
    TextStyle textStyle(const Node& node, float scale) const;
    Box scaled(const Box& box) const;
    const Zone* zoneAt(float x, float y) const;
    const Zone* shownPress() const;     // l'appui à montrer : le doigt posé, ou un toucher bref
    void pressMark(Canvas& canvas, const Box& box, float radius, float cut, float skew);
    Command command(const Zone& zone, Phase phase, float x) const;

    const Style& style_;
    std::string language_;
    const Node* root_{nullptr};
    float scale_{1};
    float width_{0}, height_{0};        // écran en unités de la maquette
    std::vector<Zone> zones_;
    std::optional<Zone> held_;
    std::optional<Zone> flash_;     // touche relâchée avant d'avoir été assez vue
    double shownAt_{-1};            // premier dessin de l'appui ; négatif : pas encore dessiné
    bool lit_{true};                // appareil en marche : voyants et afficheur
    bool animating_{false};
    bool disc_{true};
    bool spectrum_{true};
    bool overCover_{false};         // le dessin en cours est sur la pochette en fond
    Image cropped_;                 // pochette recadrée à la forme du fond
    const void* croppedFrom_{nullptr};
    double time_{0};
    int page_{0};                   // page de la grille en boutons
    decltype(Picture::rgba) tinted_;     // pochette dont `tint_` est la couleur
    Color tint_;
    int followed_{-1};              // ligne en cours suivie par la grille des pistes
    std::vector<DrawOp> drawn_;     // tracés de l'image en place
    struct Ripple {
        Point center;
        float radius{0}, width{0};
        Color color;
    };
    std::vector<Ripple> ripples_;
    std::vector<SavedPixel> under_;     // ce que les ronds recouvrent
    IRect rippled_;
};

} // namespace cdpstyle
