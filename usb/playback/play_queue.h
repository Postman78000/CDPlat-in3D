#pragma once

// File de lecture (§8.1, §8.2) : l'ordre dans lequel les pistes d'une portée sont
// jouées, selon les modes Aléatoire et Répétition. Sans fil ni entrée/sortie : la
// file donne des chemins, le moteur audio les joue. L'ordre aléatoire se déduit
// d'une graine, ce qui permet de le retrouver après un redémarrage (EF-PLY-11)

#include <cstdint>
#include <string>
#include <vector>

namespace cdpusb {

enum class ShuffleMode : int { Off = 0, Tracks = 1, Albums = 2 };
enum class RepeatMode : int { Off = 0, Track = 1, Scope = 2 };

struct QueueItem {
    std::string path;       // chemin relatif de la piste dans la clé
    std::string albumKey;   // regroupe les pistes d'un album (mode Albums)
};

// Un appui sur Préc. : retour au début de la piste après 3 s, sinon piste
// précédente (EF-PLY-04)
enum class PreviousAction { RestartTrack, PreviousTrack };
constexpr double kPreviousRestartSeconds = 3.0;
PreviousAction previousAction(double positionSeconds);

class PlayQueue {
public:
    explicit PlayQueue(uint64_t seed = 1);

    // Nouvelle portée, dans l'ordre naturel de l'affichage. `start` : piste jouée
    // en premier. Sans aléatoire, la lecture suit l'ordre à partir d'elle ; avec
    // l'aléatoire, elle ouvre un cycle où chaque piste passe une fois (en mode
    // Albums, l'album de départ finit d'abord, puis les autres albums dans le
    // désordre, puis ses pistes d'avant `start`)
    void setScope(std::vector<QueueItem> items, size_t start = 0);

    // Change les modes sans couper la piste en cours : seule la suite est
    // reconstruite (EF-PLY-16). Les pistes déjà jouées dans le cycle ne
    // reviennent qu'au cycle suivant
    void setModes(ShuffleMode shuffle, RepeatMode repeat);
    ShuffleMode shuffle() const { return shuffle_; }
    RepeatMode repeat() const { return repeat_; }

    // La portée a changé (pistes ajoutées par le scan, retirées) : `items` est la
    // nouvelle liste complète, dans l'ordre naturel. La piste en cours et les
    // pistes déjà jouées ne bougent pas ; les nouvelles pistes se placent dans
    // l'ordre naturel, ou au hasard dans la suite en aléatoire
    void update(std::vector<QueueItem> items);

    bool empty() const { return items_.empty(); }
    size_t size() const { return items_.size(); }
    const QueueItem* current() const;
    // Indice de la piste en cours dans la portée (ordre naturel)
    size_t currentIndex() const;
    // Les pistes suivantes, dans l'ordre de lecture, pour l'ouverture anticipée
    // (EF-PLY-05). Avec la répétition d'une piste, c'est cette piste
    std::vector<const QueueItem*> upcoming(size_t count) const;

    enum class Advance {
        Manual,       // touche Suivant
        TrackEnded    // la piste s'est terminée : la répétition d'une piste la rejoue
    };
    // Le moteur audio avance seul dans l'ordre ; ceci aligne la file sur la position qu'il
    // a atteinte (indice dans l'ordre de lecture). false : hors de la file
    bool setPosition(size_t position);
    // Passe à la piste suivante. false : fin de la portée sans répétition ; la file
    // revient alors au début de la portée, sans la jouer (EF-PLY-15)
    bool next(Advance reason);
    // Piste précédente de l'ordre de lecture ; false : déjà la première
    bool previous();

    // Ordre aléatoire en cours, pour la reprise : vide sans aléatoire
    uint64_t seed() const { return state_; }
    std::vector<uint32_t> order() const;
    uint32_t position() const { return static_cast<uint32_t>(pos_); }
    // Rétablit un ordre enregistré. false : incohérent avec la portée (la file est
    // inchangée)
    bool restore(uint64_t seed, const std::vector<uint32_t>& order, uint32_t position);

private:
    uint64_t draw();
    void shuffle(std::vector<uint32_t>& values);
    // Ordre de la suite : `unvisited` mélangé selon le mode, l'album de `current`
    // d'abord en mode Albums
    std::vector<uint32_t> arrange(const std::vector<uint32_t>& unvisited, size_t current);
    void visit(uint32_t index);
    void newCycle(bool avoidFirst, uint32_t last);
    void buildFrom(size_t current);

    std::vector<QueueItem> items_;
    std::vector<uint32_t> order_;   // ordre du cycle : indices dans items_
    size_t pos_{0};
    std::vector<char> visited_;
    std::vector<uint32_t> trail_;   // pistes jouées dans le cycle, la dernière en cours
    ShuffleMode shuffle_{ShuffleMode::Off};
    RepeatMode repeat_{RepeatMode::Off};
    uint64_t seed_;
    uint64_t state_;
};

} // namespace cdpusb
