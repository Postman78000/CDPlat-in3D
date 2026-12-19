// Synchronisation avec le volume du système : lecture initiale, réglages, changements
// extérieurs, arrondi du mixeur. Mixeur simulé
#include "test_check.h"

#include "core/system_volume.h"

#include <atomic>

using namespace cdp;
using std::chrono::milliseconds;

namespace {

// Mixeur à crans de 10, comme celui d'un téléphone
struct Mixer {
    std::atomic<int> level{40};
    std::atomic<int> writes{0};
};

struct Backend : IVolumeBackend {
    explicit Backend(Mixer& m) : mixer(m) {}
    int read() override { return mixer.level; }
    void write(int level) override {
        mixer.level = level < 0 ? level : (level + 5) / 10 * 10;
        ++mixer.writes;
    }
    Mixer& mixer;
};

template <typename Condition>
bool eventually(Condition condition) {
    for (int i = 0; i < 400 && !condition(); ++i) {
        std::this_thread::sleep_for(milliseconds(5));
    }
    return condition();
}

void testSync() {
    Mixer mixer;
    auto sync = std::make_shared<SystemVolumeSync>(
        [&mixer] { return std::make_unique<Backend>(mixer); }, milliseconds(5));
    VolumeLink a(sync), b(sync);
    int levelA = 0, levelB = 0;
    CHECK(a.linked() && a.gain(70) == 100);
    CHECK(a.follow(levelA) && levelA == 40);
    CHECK(b.follow(levelB) && levelB == 40);
    CHECK(mixer.writes == 0);                    // le démarrage ne règle rien

    // Réglage : appliqué au mixeur, vu par l'autre appareil, l'arrondi n'est pas renvoyé
    a.set(52);
    CHECK(eventually([&] { return mixer.writes == 1; }));
    std::this_thread::sleep_for(milliseconds(50));
    CHECK(mixer.level == 50);
    CHECK(!a.follow(levelA));
    CHECK(b.follow(levelB) && levelB == 52);

    // Changement fait en dehors du programme
    mixer.level = 80;
    CHECK(eventually([&] { return sync->state().level == 80; }));
    CHECK(a.follow(levelA) && levelA == 80);

    // Mixeur disparu : le dernier niveau est conservé
    mixer.level = -1;
    std::this_thread::sleep_for(milliseconds(50));
    CHECK(sync->state().level == 80);
}

void testStartLevel() {
    Mixer mixer;
    mixer.level = 100;
    auto sync = std::make_shared<SystemVolumeSync>(
        [&mixer] { return std::make_unique<Backend>(mixer); }, milliseconds(5), 20);
    VolumeLink link(sync);
    int level = 0;
    CHECK(link.follow(level) && level == 20);
    CHECK(eventually([&] { return mixer.level == 20; }));
    mixer.level = 70;                            // imposé une seule fois
    CHECK(eventually([&] { return sync->state().level == 70; }));
    CHECK(mixer.writes == 1);

    // Mixeur apparu après le démarrage
    Mixer late;
    late.level = -1;
    auto other = std::make_shared<SystemVolumeSync>(
        [&late] { return std::make_unique<Backend>(late); }, milliseconds(5), 20);
    CHECK(other->state().level == -1);
    late.level = 100;
    CHECK(eventually([&] { return late.level == 20; }));
    CHECK(other->state().level == 20);
}

void testUnavailable() {
    auto sync = std::make_shared<SystemVolumeSync>(
        [] { return std::unique_ptr<IVolumeBackend>(); }, milliseconds(5));
    VolumeLink link(sync);
    int level = 42;
    CHECK(!link.linked() && link.gain(70) == 70);
    CHECK(!link.follow(level) && level == 42);
    link.set(10);
    CHECK(sync->state().level == -1);
}

} // namespace

int main() {
    testSync();
    testStartLevel();
    testUnavailable();
    CHECK(!VolumeLink().linked());
    return TEST_RESULT();
}
