// File de lecture : aléatoire, répétition, précédent, changement de mode en cours de
// lecture, mise à jour de la portée et reprise de l'ordre.
// Exigences couvertes : EF-PLY-04, EF-PLY-14, EF-PLY-15, EF-PLY-16, §8.2

#include "test_check.h"
#include "usb/playback/play_queue.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace cdpusb;

namespace {

// `albums` albums de `tracks` pistes : « a1/t1 », « a1/t2 »…
std::vector<QueueItem> library(int albums, int tracks) {
    std::vector<QueueItem> items;
    for (int a = 1; a <= albums; ++a) {
        for (int t = 1; t <= tracks; ++t) {
            items.push_back({"a" + std::to_string(a) + "/t" + std::to_string(t),
                             "album" + std::to_string(a)});
        }
    }
    return items;
}

std::string albumOf(const std::string& path) {
    return path.substr(0, path.find('/'));
}

int trackOf(const std::string& path) {
    return std::stoi(path.substr(path.find('t') + 1));
}

// Pistes jouées en `count` passages à partir de la piste en cours (comprise)
std::vector<std::string> play(PlayQueue& queue, size_t count) {
    std::vector<std::string> played{queue.current()->path};
    while (played.size() < count) {
        CHECK(queue.next(PlayQueue::Advance::TrackEnded));
        played.push_back(queue.current()->path);
    }
    return played;
}

bool allDistinct(const std::vector<std::string>& paths) {
    return std::set<std::string>(paths.begin(), paths.end()).size() == paths.size();
}

void testSequential() {
    PlayQueue queue(7);
    queue.setScope(library(2, 3));
    CHECK(queue.current()->path == "a1/t1");
    const auto order = play(queue, 6);
    CHECK(order.front() == "a1/t1");
    CHECK(order.back() == "a2/t3");
    CHECK(order[3] == "a2/t1");

    // Fin de la portée sans répétition : false, retour au début sans le jouer
    CHECK(!queue.next(PlayQueue::Advance::TrackEnded));
    CHECK(queue.current()->path == "a1/t1");
    CHECK(queue.currentIndex() == 0);

    // Départ au milieu : la lecture suit l'ordre jusqu'à la fin
    queue.setScope(library(1, 5), 2);
    CHECK(queue.current()->path == "a1/t3");
    CHECK(queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.current()->path == "a1/t5");
    CHECK(!queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.current()->path == "a1/t1");

    // Précédent suit l'ordre
    queue.setScope(library(1, 5), 2);
    CHECK(queue.previous());
    CHECK(queue.current()->path == "a1/t2");
    CHECK(queue.previous());
    CHECK(!queue.previous());
    CHECK(queue.current()->path == "a1/t1");

    // Portée vide
    PlayQueue empty;
    CHECK(empty.current() == nullptr);
    CHECK(!empty.next(PlayQueue::Advance::Manual));
    CHECK(!empty.previous());
    CHECK(empty.upcoming(3).empty());

    // Une seule piste
    PlayQueue one;
    one.setScope(library(1, 1));
    CHECK(!one.next(PlayQueue::Advance::Manual));
    CHECK(one.current()->path == "a1/t1");
}

void testShuffleTracks() {
    std::set<std::vector<std::string>> orders;
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.setModes(ShuffleMode::Tracks, RepeatMode::Off);
        queue.setScope(library(4, 5), 7);
        CHECK(queue.current()->path == "a2/t3");        // la piste choisie ouvre le cycle
        const auto order = play(queue, 20);
        CHECK(allDistinct(order));                      // chaque piste une fois
        CHECK(!queue.next(PlayQueue::Advance::TrackEnded));   // le cycle est épuisé
        orders.insert(order);
    }
    CHECK(orders.size() >= 15);                         // les graines donnent des ordres différents

    // Même graine, même ordre (reprise après redémarrage)
    PlayQueue a(42);
    PlayQueue b(42);
    for (PlayQueue* queue : {&a, &b}) {
        queue->setModes(ShuffleMode::Tracks, RepeatMode::Off);
        queue->setScope(library(3, 4));
    }
    CHECK(play(a, 12) == play(b, 12));

    // Ce n'est pas l'ordre naturel
    PlayQueue c(3);
    c.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    c.setScope(library(3, 4));
    std::vector<std::string> natural;
    for (const QueueItem& item : library(3, 4)) {
        natural.push_back(item.path);
    }
    CHECK(play(c, 12) != natural);
}

void testShuffleAlbums() {
    for (uint64_t seed = 1; seed <= 20; ++seed) {
        PlayQueue queue(seed);
        queue.setModes(ShuffleMode::Albums, RepeatMode::Off);
        queue.setScope(library(5, 4));                  // départ : a1/t1
        const auto order = play(queue, 20);
        CHECK(allDistinct(order));
        // Les pistes d'un album se suivent dans l'ordre ; les albums sont mélangés
        CHECK(order.front() == "a1/t1");
        for (size_t i = 0; i < order.size(); i += 4) {
            for (size_t k = 0; k < 4; ++k) {
                CHECK(albumOf(order[i + k]) == albumOf(order[i]));
                CHECK(trackOf(order[i + k]) == static_cast<int>(k) + 1);
            }
        }
    }

    // Départ au milieu d'un album : il finit, les autres suivent, ses premières
    // pistes terminent le cycle
    PlayQueue queue(5);
    queue.setModes(ShuffleMode::Albums, RepeatMode::Off);
    queue.setScope(library(3, 4), 5);                   // a2/t2
    const auto order = play(queue, 12);
    CHECK(order[0] == "a2/t2");
    CHECK(order[1] == "a2/t3");
    CHECK(order[2] == "a2/t4");
    CHECK(order[10] == "a2/t1" || order[11] == "a2/t1");
    CHECK(order[11] == "a2/t1");
    CHECK(allDistinct(order));
    for (int block = 0; block < 2; ++block) {           // les deux autres albums, entiers
        const size_t at = 3 + static_cast<size_t>(block) * 4;
        for (size_t k = 0; k < 4; ++k) {
            CHECK(albumOf(order[at + k]) == albumOf(order[at]));
            CHECK(trackOf(order[at + k]) == static_cast<int>(k) + 1);
        }
    }
}

void testRepeat() {
    // Répétition d'une piste : la fin de piste la rejoue, Suivant passe à la suivante
    PlayQueue queue(1);
    queue.setModes(ShuffleMode::Off, RepeatMode::Track);
    queue.setScope(library(1, 3), 1);
    CHECK(queue.next(PlayQueue::Advance::TrackEnded));
    CHECK(queue.next(PlayQueue::Advance::TrackEnded));
    CHECK(queue.current()->path == "a1/t2");
    const auto upcoming = queue.upcoming(5);
    CHECK(upcoming.size() == 1 && upcoming[0]->path == "a1/t2");
    CHECK(queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.current()->path == "a1/t3");

    // Répétition de la portée, sans aléatoire : on reprend au début
    PlayQueue loop(1);
    loop.setModes(ShuffleMode::Off, RepeatMode::Scope);
    loop.setScope(library(1, 3));
    const auto order = play(loop, 7);
    CHECK(order[3] == "a1/t1");
    CHECK(order[6] == "a1/t1");
    CHECK(loop.upcoming(5).size() >= 1);
    // En fin de portée, la suite annoncée est le début
    PlayQueue end(1);
    end.setModes(ShuffleMode::Off, RepeatMode::Scope);
    end.setScope(library(1, 3), 2);
    const auto next = end.upcoming(2);
    CHECK(next.size() == 1 && next[0]->path == "a1/t1");

    // Répétition de la portée avec l'aléatoire : un nouveau mélange à chaque cycle,
    // chaque piste une fois par cycle, la première n'est pas la dernière du cycle précédent
    for (uint64_t seed = 1; seed <= 10; ++seed) {
        PlayQueue shuffled(seed);
        shuffled.setModes(ShuffleMode::Tracks, RepeatMode::Scope);
        shuffled.setScope(library(3, 4));
        std::vector<std::string> previous = play(shuffled, 12);
        CHECK(allDistinct(previous));
        for (int cycle = 0; cycle < 4; ++cycle) {
            CHECK(shuffled.next(PlayQueue::Advance::TrackEnded));
            const std::vector<std::string> now = play(shuffled, 12);
            CHECK(allDistinct(now));
            CHECK(now.front() != previous.back());
            previous = now;
        }
    }

    // Albums + répétition : les albums restent entiers à chaque cycle
    PlayQueue albums(9);
    albums.setModes(ShuffleMode::Albums, RepeatMode::Scope);
    albums.setScope(library(4, 3));
    play(albums, 12);
    for (int cycle = 0; cycle < 3; ++cycle) {
        CHECK(albums.next(PlayQueue::Advance::TrackEnded));
        const auto now = play(albums, 12);
        CHECK(allDistinct(now));
        for (size_t i = 0; i < 12; i += 3) {
            for (size_t k = 0; k < 3; ++k) {
                CHECK(albumOf(now[i + k]) == albumOf(now[i]));
                CHECK(trackOf(now[i + k]) == static_cast<int>(k) + 1);
            }
        }
    }
}

void testPreviousAction() {
    CHECK(previousAction(0.0) == PreviousAction::PreviousTrack);
    CHECK(previousAction(2.9) == PreviousAction::PreviousTrack);
    CHECK(previousAction(3.0) == PreviousAction::RestartTrack);
    CHECK(previousAction(120.0) == PreviousAction::RestartTrack);
    CHECK(kPreviousRestartSeconds == 3.0);
}

void testPreviousInShuffle() {
    PlayQueue queue(11);
    queue.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    queue.setScope(library(2, 5));
    const auto order = play(queue, 5);
    CHECK(queue.previous());
    CHECK(queue.current()->path == order[3]);
    CHECK(queue.previous());
    CHECK(queue.current()->path == order[2]);
    // Puis en avant : on retrouve les mêmes pistes
    CHECK(queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.current()->path == order[3]);
    CHECK(queue.next(PlayQueue::Advance::Manual));
    CHECK(queue.current()->path == order[4]);
}

void testModeChange() {
    const ShuffleMode modes[] = {ShuffleMode::Off, ShuffleMode::Tracks, ShuffleMode::Albums};
    for (const ShuffleMode from : modes) {
        for (const ShuffleMode to : modes) {
            PlayQueue queue(21);
            queue.setModes(from, RepeatMode::Off);
            queue.setScope(library(4, 5), 3);
            const auto played = play(queue, 6);          // 6 pistes jouées, la dernière en cours
            const std::string current = queue.current()->path;
            const size_t index = queue.currentIndex();
            queue.setModes(to, RepeatMode::Off);
            // La piste en cours ne change pas (EF-PLY-16)
            CHECK(queue.current()->path == current);
            CHECK(queue.currentIndex() == index);
            if (from == to) {
                continue;
            }
            if (to == ShuffleMode::Off) {
                // Suite dans l'ordre naturel
                const auto up = queue.upcoming(2);
                CHECK(up.size() == 2);
                if (up.size() == 2) {
                    CHECK(up[0]->path == library(4, 5)[index + 1].path);
                }
                continue;
            }
            // Les pistes déjà jouées ne reviennent pas avant la fin du cycle
            std::set<std::string> done(played.begin(), played.end());
            const size_t remaining = 20 - done.size();
            for (size_t i = 0; i < remaining; ++i) {
                CHECK(queue.next(PlayQueue::Advance::TrackEnded));
                CHECK(done.insert(queue.current()->path).second);
            }
            CHECK(done.size() == 20);
        }
    }

    // Précédent après un changement de mode : la piste jouée avant
    PlayQueue queue(4);
    queue.setScope(library(2, 4));
    queue.next(PlayQueue::Advance::Manual);
    queue.next(PlayQueue::Advance::Manual);              // a1/t3
    queue.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    CHECK(queue.previous());
    CHECK(queue.current()->path == "a1/t2");

    // Changer seulement la répétition ne touche pas la file
    PlayQueue same(6);
    same.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    same.setScope(library(2, 4));
    const std::vector<uint32_t> before = same.order();
    same.setModes(ShuffleMode::Tracks, RepeatMode::Scope);
    CHECK(same.order() == before);
}

void testUpdate() {
    // En aléatoire : la piste en cours et les pistes jouées ne bougent pas
    PlayQueue queue(8);
    queue.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    queue.setScope(library(2, 5));
    const auto played = play(queue, 3);
    std::vector<QueueItem> items = library(2, 5);
    // Une piste jamais jouée est retirée, deux nouvelles arrivent
    const std::string removed = [&] {
        for (const QueueItem& item : items) {
            if (std::find(played.begin(), played.end(), item.path) == played.end()) {
                return item.path;
            }
        }
        return std::string();
    }();
    items.erase(std::remove_if(items.begin(), items.end(),
                               [&](const QueueItem& i) { return i.path == removed; }),
                items.end());
    items.push_back({"a3/t1", "album3"});
    items.push_back({"a3/t2", "album3"});
    queue.update(items);
    CHECK(queue.size() == 11);
    CHECK(queue.current()->path == played.back());
    CHECK(queue.previous());
    CHECK(queue.current()->path == played[1]);
    CHECK(queue.previous());
    CHECK(queue.current()->path == played[0]);
    for (size_t i = 0; i < 2; ++i) {
        CHECK(queue.next(PlayQueue::Advance::Manual));
    }
    std::vector<std::string> rest{queue.current()->path};
    while (queue.next(PlayQueue::Advance::TrackEnded) && rest.size() < 20) {
        rest.push_back(queue.current()->path);
    }
    CHECK(rest.size() == 9);                             // 11 pistes, 3 déjà jouées... plus la courante
    std::vector<std::string> all = played;
    all.insert(all.end(), rest.begin() + 1, rest.end());
    CHECK(all.size() == 11);
    CHECK(allDistinct(all));
    CHECK(std::find(all.begin(), all.end(), removed) == all.end());
    CHECK(std::find(all.begin(), all.end(), "a3/t1") != all.end());
    CHECK(std::find(all.begin(), all.end(), "a3/t2") != all.end());

    // Sans aléatoire : les nouvelles pistes prennent leur place dans l'ordre
    PlayQueue ordered(1);
    ordered.setScope(library(1, 4), 1);                  // a1/t2
    std::vector<QueueItem> more = library(1, 4);
    more.insert(more.begin() + 2, {"a1/t2b", "album1"});
    ordered.update(more);
    CHECK(ordered.current()->path == "a1/t2");
    CHECK(ordered.next(PlayQueue::Advance::Manual));
    CHECK(ordered.current()->path == "a1/t2b");

    // La piste en cours disparaît : la suivante la remplace
    PlayQueue gone(1);
    gone.setScope(library(1, 4), 1);
    std::vector<QueueItem> without = library(1, 4);
    without.erase(without.begin() + 1);
    gone.update(without);
    CHECK(gone.current()->path == "a1/t3");

    // Portée vidée
    gone.update({});
    CHECK(gone.current() == nullptr);
    CHECK(gone.empty());
}

void testRestore() {
    PlayQueue original(33);
    original.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    original.setScope(library(3, 4));
    play(original, 5);
    const std::vector<uint32_t> order = original.order();
    const uint32_t position = original.position();
    const uint64_t seed = original.seed();
    CHECK(order.size() == 12);

    PlayQueue restored(1);
    restored.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    restored.setScope(library(3, 4));
    CHECK(restored.restore(seed, order, position));
    CHECK(restored.current()->path == original.current()->path);
    for (int i = 0; i < 7; ++i) {
        CHECK(restored.next(PlayQueue::Advance::TrackEnded) ==
              original.next(PlayQueue::Advance::TrackEnded));
        CHECK(restored.current()->path == original.current()->path);
    }
    // Les pistes déjà jouées sont retrouvées par Précédent
    CHECK(restored.previous());

    // Ordre incohérent avec la portée : refusé, file inchangée
    PlayQueue other(2);
    other.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    other.setScope(library(3, 4));
    const std::string before = other.current()->path;
    CHECK(!other.restore(seed, std::vector<uint32_t>(order.begin(), order.end() - 1), 0));
    std::vector<uint32_t> duplicate = order;
    duplicate[1] = duplicate[0];
    CHECK(!other.restore(seed, duplicate, 0));
    std::vector<uint32_t> outside = order;
    outside[0] = 99;
    CHECK(!other.restore(seed, outside, 0));
    CHECK(!other.restore(seed, order, 12));
    CHECK(other.current()->path == before);
    // Sans aléatoire, rien à restaurer
    PlayQueue plain(1);
    plain.setScope(library(1, 3));
    CHECK(plain.order().empty());
    CHECK(!plain.restore(1, {0, 1, 2}, 0));
}

void testUpcoming() {
    PlayQueue queue(1);
    queue.setScope(library(1, 6), 1);
    const auto up = queue.upcoming(3);
    CHECK(up.size() == 3);
    CHECK(up[0]->path == "a1/t3" && up[1]->path == "a1/t4" && up[2]->path == "a1/t5");
    CHECK(queue.upcoming(0).empty());
    CHECK(queue.upcoming(100).size() == 4);
    // L'ouverture anticipée voit la piste que next() va rendre en aléatoire
    PlayQueue shuffled(5);
    shuffled.setModes(ShuffleMode::Tracks, RepeatMode::Off);
    shuffled.setScope(library(2, 4));
    for (int i = 0; i < 7; ++i) {
        const auto next = shuffled.upcoming(1);
        CHECK(next.size() == 1);
        std::string expected = next[0]->path;
        shuffled.next(PlayQueue::Advance::TrackEnded);
        CHECK(shuffled.current()->path == expected);
    }
}

} // namespace

int main() {
    testSequential();
    testShuffleTracks();
    testShuffleAlbums();
    testRepeat();
    testPreviousAction();
    testPreviousInShuffle();
    testModeChange();
    testUpdate();
    testRestore();
    testUpcoming();
    return TEST_RESULT();
}
