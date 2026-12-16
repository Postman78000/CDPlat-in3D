#pragma once

// Dessine un style avec l'état d'un appareil, et traduit les contacts en commandes du contrat

#include "node.h"
#include "style/contrat/contract.h"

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
    };

    bool visible(const Node& node, const ScreenState& state) const;
    bool matches(const std::string& condition, const ScreenState& state) const;
    float preferred(const Node& node, const ScreenState& state, bool horizontal) const;
    void paint(Canvas& canvas, const Node& node, Box box, const ScreenState& state, bool active);
    void children(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active);
    void leaf(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state, bool active);
    void list(Canvas& canvas, const Node& node, const Box& box, const ScreenState& state);
    TextStyle textStyle(const Node& node, float scale) const;
    Box scaled(const Box& box) const;
    const Zone* zoneAt(float x, float y) const;
    Command command(const Zone& zone, Phase phase, float x) const;

    const Style& style_;
    std::string language_;
    const Node* root_{nullptr};
    float scale_{1};
    float width_{0}, height_{0};        // écran en unités de la maquette
    std::vector<Zone> zones_;
    const Node* held_{nullptr};
    int heldValue_{0};
};

} // namespace cdpstyle
