#pragma once

// Ordre de lecture d'un CD : suite des plages ou tirage sans répétition, avec ou sans
// reprise du disque. Sans matériel, donc testable ; un seul fil l'appelle

#include <algorithm>
#include <numeric>
#include <random>
#include <vector>

namespace cdp {

class CdPlayOrder {
public:
    explicit CdPlayOrder(unsigned seed = std::random_device{}()) : random_(seed) {}

    // Disque changé ou mode aléatoire modifié : le prochain tirage repart de la plage en cours
    void reset() { order_.clear(); }

    // Plage qui suit (`step` = 1) ou précède (-1) `current`, de 1 à `count`. `ended` : la
    // lecture est arrivée d'elle-même au bout de la plage ; 0 : elle s'arrête là. À la
    // demande de l'utilisateur, la liste est toujours bouclée
    int next(int current, int count, int step, bool shuffle, bool repeat, bool ended) {
        if (count <= 0) {
            return 0;
        }
        if (!shuffle) {
            const int track = current + step;
            if (track >= 1 && track <= count) {
                return track;
            }
            return ended && !repeat ? 0 : (step > 0 ? 1 : count);
        }
        if (static_cast<int>(order_.size()) != count) {
            draw(current, count);
        }
        const int at = static_cast<int>(std::find(order_.begin(), order_.end(), current) - order_.begin());
        const int to = at + step;
        if (to >= 0 && to < count) {
            return order_[static_cast<size_t>(to)];
        }
        if (step < 0) {
            return order_.back();
        }
        if (ended && !repeat) {
            order_.clear();         // une relecture tirera un nouvel ordre
            return 0;
        }
        draw(current, count);       // nouveau tour : la plage en cours d'abord, déjà entendue
        return order_[static_cast<size_t>(count > 1 ? 1 : 0)];
    }

private:
    void draw(int current, int count) {
        order_.resize(static_cast<size_t>(count));
        std::iota(order_.begin(), order_.end(), 1);
        std::shuffle(order_.begin(), order_.end(), random_);
        const auto found = std::find(order_.begin(), order_.end(), current);
        if (found != order_.end()) {
            std::iter_swap(order_.begin(), found);
        }
    }

    std::mt19937 random_;
    std::vector<int> order_;
};

} // namespace cdp
