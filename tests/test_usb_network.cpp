// Lecture réseau et arrachement d'une clé pendant la lecture : coupure courte sans
// effet, coupure longue = pause et reprise à la même position, lecture bloquée qui ne
// revient pas, arrêt rapide. Exigences couvertes : EF-SRC-04, EF-SRC-08, §3.4

#include "usb_io_support.h"
#include "usb_test_support.h"

#include <cstdint>

using namespace cdpusb;
using namespace usbtest;
using Type = EngineEvent::Type;

namespace {

constexpr unsigned kRate = 44100;
constexpr double kLengthSeconds = 20.0;

// WAV stéréo 16 bits : un sinus de 997 Hz
std::shared_ptr<std::vector<uint8_t>> makeWav(double seconds) {
    const size_t frames = static_cast<size_t>(seconds * kRate);
    auto bytes = std::make_shared<std::vector<uint8_t>>();
    const auto put32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) bytes->push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const auto put16 = [&](uint16_t v) { for (int i = 0; i < 2; ++i) bytes->push_back(static_cast<uint8_t>(v >> (8 * i))); };
    const auto tag = [&](const char* t) { for (int i = 0; i < 4; ++i) bytes->push_back(static_cast<uint8_t>(t[i])); };
    tag("RIFF");
    put32(static_cast<uint32_t>(36 + frames * 4));
    tag("WAVE");
    tag("fmt ");
    put32(16);
    put16(1);
    put16(2);
    put32(kRate);
    put32(kRate * 4);
    put16(4);
    put16(16);
    tag("data");
    put32(static_cast<uint32_t>(frames * 4));
    for (size_t i = 0; i < frames; ++i) {
        const int16_t sample = static_cast<int16_t>(std::lround(tone(i, kRate) * 32767.0));
        put16(static_cast<uint16_t>(sample));
        put16(static_cast<uint16_t>(sample));
    }
    return bytes;
}

struct Network {
    std::shared_ptr<Gate> gate = std::make_shared<Gate>();
    std::shared_ptr<std::vector<uint8_t>> wav;
    std::unique_ptr<Rig> rig;

    // `prefetch` : octets d'avance du fil d'E/S ; `stallMs` : délai de la lecture bloquée
    Network(size_t prefetch, int stallMs, int openMs = 400) {
        wav = makeWav(kLengthSeconds);
        EngineOptions options = Rig::defaults();
        options.io.blockBytes = 16 * 1024;
        options.io.prefetchBytes = prefetch;
        options.io.stallTimeoutMs = stallMs;
        options.io.openTimeoutMs = openMs;
        auto gateCopy = gate;
        auto data = wav;
        options.ioBackend = [gateCopy, data](const std::filesystem::path&) {
            return std::unique_ptr<IFileBackend>(new GateBackend(gateCopy, data));
        };
        rig = std::make_unique<Rig>(kRate, options);
    }
    ~Network() {
        gate->releaseAll();
        if (rig->engine) {
            rig->engine->abortIo();
        }
    }

    // Demande du son comme un périphérique, jusqu'à `condition` ; rend le nombre de
    // trames obtenues
    template <typename Condition>
    bool pumpUntil(Condition condition) {
        return rig->waitFor([&] {
            rig->state->pull(0, rig->sound);
            for (;;) {
                const size_t available = rig->engine->renderableFrames(1024);
                if (available == 0) {
                    break;
                }
                rig->state->pull(available, rig->sound);
            }
            return condition();
        });
    }
};

const std::vector<std::filesystem::path> kTrack{std::filesystem::path("reseau.wav")};

// Écart maximal avec le sinus idéal sur [from, to)
double deviation(const std::vector<float>& sound, size_t from, size_t to, size_t offset = 0) {
    double worst = 0;
    for (size_t i = from; i < to && i * 2 < sound.size(); ++i) {
        worst = std::max(worst, std::fabs(static_cast<double>(sound[i * 2]) - tone(i + offset, kRate)));
    }
    return worst;
}

// Coupure plus courte que l'avance : personne ne l'entend
void testShortOutage() {
    Network net(2 * 1024 * 1024, 400);     // 2 Mo d'avance : plus de 10 s de ce WAV
    net.rig->engine->play(kTrack);
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= kRate; }));
    net.gate->blockReads(true);
    const size_t before = net.rig->frames();
    // 5 s de son demandées pendant la coupure : tout vient des octets déjà reçus
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= before + 5 * kRate; }));
    net.gate->blockReads(false);
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= before + 8 * kRate; }));
    CHECK(net.rig->count(Type::NetworkLost) == 0);
    CHECK(net.rig->count(Type::TrackSkipped) == 0);
    CHECK(net.rig->engine->status().underruns == 0);
    CHECK(deviation(net.rig->sound, 0, net.rig->frames()) < 1e-3);   // sinus continu
}

// Coupure plus longue que l'avance : pause, puis reprise à la même position
void testLongOutage() {
    Network net(128 * 1024, 300);          // environ 0,7 s d'avance
    net.rig->engine->play(kTrack);
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= kRate; }));
    net.gate->blockReads(true);
    CHECK(net.pumpUntil([&] { return net.rig->count(Type::NetworkLost) > 0; }));
    net.rig->sync();
    EngineStatus paused = net.rig->engine->status();
    CHECK(paused.state == EngineState::Paused);
    const size_t heard = net.rig->frames();
    CHECK(heard > kRate && heard < 8 * kRate);        // ni plus tôt ni après tout le fichier
    // La position affichée est celle du dernier son entendu
    CHECK(std::fabs(paused.position - static_cast<double>(heard) / kRate) < 0.1);
    CHECK(net.rig->count(Type::TrackSkipped) == 0 && net.rig->count(Type::Finished) == 0);
    // Elle ne bouge plus tant que le réseau est coupé
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(net.rig->engine->status().state == EngineState::Paused);
    CHECK(net.rig->engine->renderableFrames(1) == 0);

    net.gate->blockReads(false);
    net.rig->engine->resume();                          // Lecture, une fois le réseau revenu
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= heard + 2 * kRate; }));
    CHECK(net.rig->engine->status().state == EngineState::Playing);
    // Le son reprend au même point du sinus, à quelques millisecondes près
    CHECK(net.pumpUntil([&] { return net.rig->ended(); }));
    CHECK(net.rig->count(Type::Finished) == 1);
    // Tout le fichier a été entendu, à la perte du tampon près
    const double heardSeconds = static_cast<double>(net.rig->frames()) / kRate;
    CHECK(heardSeconds > kLengthSeconds - 0.2 && heardSeconds < kLengthSeconds + 0.5);
    // Sinus continu avant la coupure ; après, fréquence conservée
    CHECK(deviation(net.rig->sound, 0, heard) < 1e-3);
    CHECK(std::fabs(frequency(*net.rig, heard + 4096, kRate / 4) - kToneHz) < 15.0);
}

// Retrait de la clé : la lecture bloquée est interrompue tout de suite (EF-SRC-04)
void testAbortWhileBlocked() {
    Network net(64 * 1024, 30000);         // 30 s : sans annulation, la commande attendrait
    net.rig->engine->play(kTrack);
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= kRate / 2; }));
    net.gate->blockReads(true);
    // Le décodage finit par attendre le réseau
    CHECK(waitUntil([&] { return net.gate->inBlockedRead.load(); }));
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    const auto begin = std::chrono::steady_clock::now();
    net.rig->engine->abortIo();
    net.rig->engine->stop();
    CHECK(net.rig->engine->sync(2000));
    const double took = secondsSince(begin);
    std::printf("arrêt d'une lecture bloquée : %.0f ms\n", took * 1000);
    CHECK(took < 0.2);                                  // « moins de 200 ms »
    net.rig->collect();
    CHECK(net.rig->engine->status().state == EngineState::Stopped);
    CHECK(net.rig->count(Type::TrackSkipped) == 0);
    CHECK(net.rig->count(Type::NetworkLost) == 0);
    // Le moteur est de nouveau disponible : une autre lecture démarre
    net.gate->releaseAll();
    net.rig->engine->play(kTrack);
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= kRate / 4; }));
    CHECK(net.rig->engine->status().state == EngineState::Playing);
}

// Fermeture du moteur pendant une lecture bloquée : sans attendre
void testDestroyWhileBlocked() {
    auto net = std::make_unique<Network>(64 * 1024, 30000);
    net->rig->engine->play(kTrack);
    net->rig->sync();
    CHECK(net->pumpUntil([&] { return net->rig->frames() >= kRate / 2; }));
    net->gate->blockReads(true);
    CHECK(waitUntil([&] { return net->gate->inBlockedRead.load(); }));
    std::this_thread::sleep_for(std::chrono::milliseconds(700));
    const auto begin = std::chrono::steady_clock::now();
    net->rig->engine.reset();
    const double took = secondsSince(begin);
    std::printf("fermeture du moteur pendant une lecture bloquée : %.0f ms\n", took * 1000);
    CHECK(took < 1.5);
    net->gate->releaseAll();
    CHECK(waitUntil([&] { return net->gate->closed.load(); }));
}

// Ouverture du fichier qui ne revient pas : pause, puis lecture une fois le réseau revenu
void testOpenThatNeverReturns() {
    Network net(64 * 1024, 300, 400);
    net.gate->blockOpen(true);
    net.rig->engine->play(kTrack);
    net.rig->sync();
    CHECK(net.rig->waitFor([&] { return net.rig->count(Type::NetworkLost) > 0; }));
    CHECK(net.rig->engine->status().state == EngineState::Paused);
    CHECK(net.rig->count(Type::Finished) == 0 && net.rig->count(Type::TrackSkipped) == 0);
    net.gate->blockOpen(false);
    net.rig->engine->resume();
    net.rig->sync();
    CHECK(net.pumpUntil([&] { return net.rig->frames() >= kRate / 2; }));
    CHECK(net.rig->engine->status().state == EngineState::Playing);
    CHECK(deviation(net.rig->sound, 0, net.rig->frames()) < 1e-3);
}

// Une vraie erreur de lecture n'est pas une coupure réseau : la piste est sautée
void testReadErrorIsNotNetworkLoss() {
    Network net(64 * 1024, 300);
    net.gate->failAt = 400000;               // à peu près 2,3 s
    net.rig->engine->play(kTrack);
    net.rig->sync();
    // La lecture tolère l'erreur : le son joué jusque-là est rendu, puis la file continue
    CHECK(net.pumpUntil([&] { return net.rig->ended(); }));
    CHECK(net.rig->count(Type::NetworkLost) == 0);
    CHECK(net.rig->count(Type::Finished) == 1);
    const double heard = static_cast<double>(net.rig->frames()) / kRate;
    CHECK(heard > 1.5 && heard < 4.0);
}

} // namespace

int main() {
    testShortOutage();
    testLongOutage();
    testAbortWhileBlocked();
    testDestroyWhileBlocked();
    testOpenThatNeverReturns();
    testReadErrorIsNotNetworkLoss();
    return TEST_RESULT();
}
