// Commandes du moteur audio du lecteur USB : file, pause, volume, erreurs et
// sortie (EF-PLY-04, 07, 15, 17, EF-FMT-01, 02, 10 à 12)
#include "usb_test_support.h"

using namespace cdpusb;
using namespace usbtest;
using Type = EngineEvent::Type;

namespace {

constexpr unsigned kRate = 44100;
const std::vector<std::string> kThree{"paliers.flac", "paliers.flac", "paliers.flac"};

// Attend que l'état publié vérifie la condition
template <typename Condition>
bool statusBecomes(Rig& rig, Condition condition) {
    return rig.waitFor([&] { return condition(rig.engine->status()); });
}

// Son rendu après la commande, une fois la file de nouveau prête
double nextFrequency(Rig& rig) {
    rig.sync();
    rig.sound.clear();
    rig.pump(kRate / 5);
    return frequency(rig, 512, kRate / 10);
}

void testPositionAndPrevious() {
    Rig rig;
    rig.engine->play(files(kThree), 1);
    rig.sync();
    rig.pump(kRate * 2);
    // La position suit le son demandé par la sortie, pas le décodage (EF-PLY-07)
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Playing && s.index == 1 &&
               std::fabs(s.position - 2.0) < 0.05;
    }));
    CHECK(rig.engine->status().info.codec == "FLAC");
    // Avant 3 s : piste précédente
    rig.engine->previous();
    rig.sync();
    CHECK(statusBecomes(rig, [](const EngineStatus& s) { return s.index == 0; }));
    rig.pump(kRate * 4);
    // Après 3 s : début de la même piste
    rig.engine->previous();
    CHECK(std::fabs(nextFrequency(rig) - 300) < 10);
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.index == 0 && s.position < 0.5;
    }));
    // Sur la première piste, avant 3 s : on y reste
    rig.engine->previous();
    rig.sync();
    CHECK(rig.engine->status().index == 0);
    rig.engine->next();
    rig.engine->next();
    rig.engine->next();   // pas de quatrième piste
    rig.sync();
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.index == 2 && s.state == EngineState::Playing;
    }));
    rig.engine->seek(7.5);
    CHECK(std::fabs(nextFrequency(rig) - 1000) < 10);
}

void testLatency() {
    Rig rig;
    rig.state->latency = kRate / 10;
    rig.engine->play(files({"paliers.flac"}));
    rig.sync();
    rig.pump(kRate);
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return std::fabs(s.position - 0.9) < 0.02;
    }));
}

void testPauseStop() {
    Rig rig;
    rig.engine->play(files({"paliers.flac"}), 0, 5.0);
    rig.sync();
    rig.pump(kRate);
    rig.engine->pause();
    rig.sync();
    std::vector<float> silence;
    CHECK(rig.state->pull(4096, silence));
    CHECK(std::all_of(silence.begin(), silence.end(), [](float v) { return v == 0.0f; }));
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Paused && std::fabs(s.position - 6.0) < 0.05;
    }));
    rig.engine->resume();
    CHECK(std::fabs(nextFrequency(rig) - 900) < 10);   // 6e seconde
    // Stop : retour au début de la piste (EF-PLY-15)
    rig.engine->stop();
    rig.sync();
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Stopped && s.position == 0 && s.index == 0;
    }));
    rig.engine->resume();
    CHECK(std::fabs(nextFrequency(rig) - 300) < 10);
    CHECK(rig.engine->status().underruns == 0);
}

void testFinish() {
    Rig rig;
    rig.playAll(files({"sinus1.flac", "sinus2.flac"}));
    CHECK(rig.count(Type::Finished) == 1);
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Stopped && s.index == 0 && s.position == 0;
    }));
}

void testVolume() {
    Rig rig;
    rig.engine->play(files({"paliers.flac"}));
    rig.sync();
    rig.pump(kRate / 5);
    CHECK(std::fabs(peak(rig, 1000, rig.frames()) - kAmplitude) < 0.001);
    const auto levelAfter = [&rig] {
        const size_t from = rig.frames();
        rig.pump(kRate / 5);
        // Au-delà de la rampe de 20 ms : l'effet est immédiat (ENF-05)
        return peak(rig, from + kRate / 40, rig.frames());
    };
    rig.engine->setVolume(80);   // -12 dB selon la loi commune
    CHECK(std::fabs(levelAfter() - kAmplitude * std::pow(10.0, -12.0 / 20)) < 0.001);
    rig.engine->setMuted(true);
    CHECK(levelAfter() == 0);
    rig.engine->setVolume(100);   // un changement de volume rétablit le son
    CHECK(std::fabs(levelAfter() - kAmplitude) < 0.001);
    rig.engine->setVolume(0);
    CHECK(levelAfter() == 0);
    rig.engine->setVolume(500);
    CHECK(rig.engine->volume() == 100);
}

void testScrub() {
    Rig rig;
    rig.engine->play(files({"paliers.flac"}));
    rig.sync();
    rig.pump(kRate);
    rig.engine->scrub(1);
    rig.sync();
    std::vector<float> muted;
    rig.state->pull(kRate / 2, muted);   // 0,5 s à x8 : 4 s de plus
    CHECK(std::all_of(muted.begin(), muted.end(), [](float v) { return v == 0.0f; }));
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.scrubbing && std::fabs(s.position - 5.0) < 0.1;
    }));
    rig.engine->scrub(0);
    CHECK(std::fabs(nextFrequency(rig) - 800) < 10);
    CHECK(!rig.engine->status().scrubbing);
    // Retour jusqu'au début : la position ne passe pas sous zéro
    rig.engine->scrub(-1);
    rig.sync();
    rig.state->pull(kRate * 2, muted);
    CHECK(statusBecomes(rig, [](const EngineStatus& s) { return s.position == 0; }));
    rig.engine->scrub(0);
    CHECK(std::fabs(nextFrequency(rig) - 300) < 10);
}

void testUnreadable() {
    {   // Un fichier illisible est sauté sans arrêter la lecture
        Rig rig;
        rig.playAll(files({"sinus1.flac", "corrompu.mp3", "sans_audio.mp4", "sinus2.flac"}));
        CHECK(rig.count(Type::Finished) == 1);
        CHECK(rig.count(Type::TrackStarted) == 2);
        // La piste sans son est ignorée sans message
        CHECK(rig.count(Type::TrackSkipped) == 1);
        CHECK(rig.frames() == 2 * 30870);
    }
    {   // Cinq à la suite : arrêt
        Rig rig;
        rig.playAll(files({"corrompu.mp3", "corrompu.flac", "corrompu.mp3", "corrompu.flac",
                           "corrompu.mp3", "sinus1.flac"}));
        CHECK(rig.count(Type::Failed) == 1);
        CHECK(rig.count(Type::TrackStarted) == 0);
        CHECK(rig.events.back().message == "FICHIERS ILLISIBLES");
    }
    {   // Rien de lisible : la lecture se termine
        Rig rig;
        rig.playAll(files({"corrompu.mp3"}));
        CHECK(rig.count(Type::Finished) == 1);
    }
}

void testNoAacDecoder() {
    // Les pistes AAC sont sautées, les autres lues (EF-FMT-12), sans compter
    // comme illisibles
    Rig rig;
    rig.playAll(files({"sinus1.aac.m4a", "sinus2.aac.m4a", "sinus3.aac.m4a", "brut.aac",
                       "itunes1.m4a", "itunes2.m4a", "sinus1.flac", "sinus2.alac.m4a"}));
    CHECK(rig.count(Type::TrackSkipped) == 6);
    CHECK(rig.count(Type::TrackStarted) == 2);
    CHECK(rig.count(Type::Failed) == 0);
    CHECK(std::all_of(rig.events.begin(), rig.events.end(), [](const EngineEvent& e) {
        return e.type != Type::TrackSkipped || e.reason == OpenResult::NoAacDecoder;
    }));
}

void testOutput() {
    Rig rig;
    CHECK(rig.state->opens == 0);   // fermée tant que rien n'est demandé
    rig.engine->activate();
    rig.sync();
    CHECK(rig.state->opens == 1);
    rig.engine->play(files({"sinus1.flac", "hd.flac", "paliers.opus"}));
    rig.sync();
    rig.pump(kRate * 2);
    CHECK(rig.state->opens == 1);   // aucun changement de format ne la rouvre

    // Libération pour un autre appareil (EF-FMT-10), puis reprise à la position
    CHECK(rig.engine->release(3000));
    std::vector<float> none;
    CHECK(!rig.state->pull(64, none));
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Stopped && s.outputRate == 0 && s.position > 0;
    }));
    const EngineStatus released = rig.engine->status();
    rig.engine->resume();
    rig.sync();
    CHECK(rig.state->opens == 2);
    rig.pump(kRate / 10);
    CHECK(statusBecomes(rig, [&](const EngineStatus& s) {
        return s.index == released.index && s.position >= released.position + 0.099;
    }));

    // Périphérique perdu : réouverture sans arrêter la lecture (EF-FMT-11)
    const double before = rig.engine->status().position;
    {
        std::lock_guard<std::mutex> lock(rig.state->mutex);
        rig.state->rate = 48000;
        rig.state->failed = true;
    }
    CHECK(rig.waitFor([&] {
        std::lock_guard<std::mutex> lock(rig.state->mutex);
        return rig.state->opens == 3;
    }));
    CHECK(statusBecomes(rig, [&](const EngineStatus& s) {
        return s.state == EngineState::Playing && s.outputRate == 48000 &&
               s.index == released.index && std::fabs(s.position - before) < 0.05;
    }));
    rig.pump(4800);
    CHECK(rig.count(Type::Failed) == 0);

    // Réouverture impossible : pause et message
    {
        std::lock_guard<std::mutex> lock(rig.state->mutex);
        rig.state->refuse = true;
        rig.state->failed = true;
    }
    CHECK(statusBecomes(rig, [](const EngineStatus& s) {
        return s.state == EngineState::Paused && s.outputRate == 0;
    }));
    rig.collect();
    CHECK(rig.count(Type::Failed) == 1);
    CHECK(rig.events.back().message.rfind("SORTIE AUDIO INDISPONIBLE", 0) == 0);
}

void testRapidCommands() {
    // Des commandes données sans attendre ne bloquent ni ne plantent le moteur
    Rig rig;
    for (int i = 0; i < 20; ++i) {
        rig.engine->play(files(kThree), static_cast<size_t>(i % 3), i % 5);
        rig.engine->next();
        rig.engine->scrub(i % 2 ? 1 : -1);
        rig.engine->previous();
        rig.engine->seek(11.9);
        rig.engine->pause();
        rig.engine->scrub(0);
        rig.engine->resume();
        std::vector<float> sink;
        rig.state->pull(512, sink);
        if (i % 4 == 0) {
            rig.engine->stop();
        }
        if (i % 7 == 0) {
            CHECK(rig.engine->release(3000));
        }
    }
    rig.sync();
}

} // namespace

// « Clic » d'insertion de la clé : bref, sans bruit ensuite, et abandonné sous un son en cours
void testClick() {
    Rig rig;
    rig.engine->activate();
    rig.sync();
    rig.sound.clear();
    rig.state->pull(kRate / 10, rig.sound);
    float quiet = 0;
    for (const float sample : rig.sound) {
        quiet = std::max(quiet, std::fabs(sample));
    }
    CHECK(quiet == 0.0f);                              // sans demande, silence
    rig.sound.clear();
    rig.engine->playClick();
    rig.state->pull(kRate / 10, rig.sound);
    float peak = 0;
    float tail = 0;
    for (size_t i = 0; i < rig.frames(); ++i) {
        peak = std::max(peak, std::fabs(rig.left(i)));
        if (i > kRate / 20) {
            tail = std::max(tail, std::fabs(rig.left(i)));
        }
        CHECK(rig.left(i) == rig.sound[i * 2 + 1]);    // même signal à gauche et à droite
    }
    CHECK(peak > 0.05f && peak < 0.5f);
    CHECK(tail == 0.0f);                               // bref : moins de 50 ms
    // Muet : aucun son
    rig.engine->setMuted(true);
    rig.sound.clear();
    rig.engine->playClick();
    rig.state->pull(kRate / 10, rig.sound);
    float muted = 0;
    for (const float sample : rig.sound) {
        muted = std::max(muted, std::fabs(sample));
    }
    CHECK(muted == 0.0f);
}

// Reprise : fondu d'entrée de 300 ms, absent d'une lecture ordinaire (EF-PLY-13)
void testFadeIn() {
    const auto peak = [](Rig& rig, size_t from, size_t count) {
        float best = 0;
        for (size_t i = from; i < from + count && i < rig.frames(); ++i) {
            best = std::max(best, std::fabs(rig.left(i)));
        }
        return best;
    };
    Rig faded;
    faded.engine->play(files({"paliers.flac"}), 0, 0.0, true);
    faded.sync();
    faded.pump(kRate);
    Rig plain;
    plain.engine->play(files({"paliers.flac"}), 0, 0.0, false);
    plain.sync();
    plain.pump(kRate);
    CHECK(faded.frames() >= kRate && plain.frames() >= kRate);
    const float reference = peak(plain, kRate / 2, kRate / 10);
    CHECK(reference > 0.05f);
    // Au début, presque rien ; à mi-chemin, la moitié environ ; après 300 ms, le niveau normal
    CHECK(peak(faded, 0, 200) < 0.1f * reference);
    const float middle = peak(faded, static_cast<size_t>(kRate * 0.14), static_cast<size_t>(kRate * 0.02));
    CHECK(middle > 0.25f * reference && middle < 0.75f * reference);
    CHECK(std::fabs(peak(faded, kRate / 2, kRate / 10) - reference) < 0.02f * reference);
    CHECK(peak(plain, 0, 200) > 0.5f * reference);                    // lecture ordinaire : pas de fondu
}

int main() {
    testPositionAndPrevious();
    testLatency();
    testPauseStop();
    testFinish();
    testVolume();
    testScrub();
    testUnreadable();
    testNoAacDecoder();
    testOutput();
    testRapidCommands();
    testClick();
    testFadeIn();
    return TEST_RESULT();
}
