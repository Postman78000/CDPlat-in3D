// Formats, enchaînement sans blanc, déplacements et ReplayGain du lecteur USB sur
// de vrais fichiers (EF-FMT-01 à 06 et 09, EF-PLY-05, 06, 10, ENF-16).
// « --aac » : les cas AAC, avec chaque décodeur de la machine ; code 77 s'il n'y
// en a aucun
#include "usb_test_support.h"

#include <cstring>
#include <functional>

using namespace cdpusb;
using namespace usbtest;

namespace {

constexpr double kMaxStep = 0.001;     // -60 dBFS (§12)
constexpr size_t kEdge = 1024;         // trames examinées de part et d'autre
// Garde-fou des formats avec perte, et non critère d'acceptation : un son muet,
// décalé ou manquant à une frontière donnerait 0,25
constexpr double kLossySanity = 0.06;

bool isLossless(const std::string& extension) {
    return extension == "flac" || extension == "alac.m4a" || extension == "wav" ||
           extension == "aiff" || extension == "wv";
}

// Trois pistes d'un sinus continu : la sortie doit le redonner d'un seul tenant.
// Le seuil de -60 dBFS est exigé des formats sans perte. Avec perte, chaque
// fichier encodé à part s'écarte du signal à ses bords : l'écart est mesuré et
// signalé, la décision sur ce critère revenant à l'auteur
void checkGapless(const std::string& prefix, const std::string& extension, unsigned rate,
                  size_t partFrames, unsigned outputRate,
                  std::unique_ptr<cdpaac::AacDecoderChain> aac = noAac()) {
    Rig rig(outputRate, Rig::defaults(), std::move(aac));
    rig.playAll(files({prefix + "1." + extension, prefix + "2." + extension,
                       prefix + "3." + extension}));
    const size_t total = static_cast<size_t>(
        std::llround(3.0 * static_cast<double>(partFrames) * outputRate / rate));
    const long long error =
        static_cast<long long>(rig.frames()) - static_cast<long long>(total);
    CHECK(std::llabs(error) <= (outputRate == rate ? 0 : 2));
    CHECK(rig.count(EngineEvent::Type::TrackStarted) == 3);
    CHECK(rig.count(EngineEvent::Type::TrackSkipped) == 0);
    CHECK(rig.engine->status().underruns == 0);

    const size_t first = total / 3, second = 2 * total / 3;
    // Écart propre au format, loin des frontières et des bords du morceau
    const double middle =
        std::max({residual(rig, 4096, first - 4096), residual(rig, first + 4096, second - 4096),
                  residual(rig, second + 4096, total - 4096)});
    const double edges = std::max(residual(rig, first - kEdge, first + kEdge),
                                  residual(rig, second - kEdge, second + kEdge));
    const bool met = edges - middle <= kMaxStep;
    std::printf("  %-10s %6u Hz : %zu trames (%+lld), ecart %.5f, aux frontieres %.5f%s\n",
                extension.c_str(), outputRate, rig.frames(), error, middle, edges,
                met ? "" : "  [-60 dBFS non atteint]");
    CHECK(middle < 0.02);
    if (isLossless(extension)) {
        CHECK(met);
    } else {
        CHECK(edges <= kLossySanity);
    }
}

// L'enchaînement n'ajoute ni ne retire rien : la sortie est, échantillon pour
// échantillon, la suite des trois pistes lues séparément
void checkJoin(const std::string& prefix, const std::string& extension, unsigned rate,
               const std::function<std::unique_ptr<cdpaac::AacDecoderChain>()>& aac) {
    std::vector<float> separate;
    for (int part = 1; part <= 3; ++part) {
        Rig alone(rate, Rig::defaults(), aac());
        alone.playAll(files({prefix + std::to_string(part) + "." + extension}));
        separate.insert(separate.end(), alone.sound.begin(), alone.sound.end());
    }
    Rig joined(rate, Rig::defaults(), aac());
    joined.playAll(files({prefix + "1." + extension, prefix + "2." + extension,
                          prefix + "3." + extension}));
    CHECK(joined.sound == separate);
}

void testGapless() {
    for (const char* extension : {"mp3", "alac.m4a", "flac", "ogg", "wav", "aiff", "wv"}) {
        checkGapless("sinus", extension, 44100, 30870, 44100);
    }
    checkGapless("sinus", "opus", 48000, 33600, 48000);
    for (const char* extension : {"mp3", "flac", "ogg"}) {
        checkJoin("sinus", extension, 44100, noAac);
    }
    checkJoin("sinus", "opus", 48000, noAac);
    // Rééchantillonnage vers le taux de la sortie, sans rupture entre les pistes
    checkGapless("sinus", "flac", 44100, 30870, 48000);
    checkGapless("sinus", "mp3", 44100, 30870, 48000);
}

void testRateChange() {
    // 44,1 kHz puis 192 kHz puis 44,1 kHz, sans perdre la fin de chaque piste
    Rig rig(48000);
    rig.playAll(files({"sinus1.flac", "hd.flac", "mono.flac"}));
    const double expected = (30870.0 / 44100 + 0.25 + 0.4) * 48000;
    CHECK(std::fabs(static_cast<double>(rig.frames()) - expected) <= 3);
    CHECK(rig.count(EngineEvent::Type::TrackStarted) == 3);
}

TrackInfo info(const std::string& name, OpenResult expected = OpenResult::Ok) {
    auto aac = noAac();
    TrackSource source;
    std::string error;
    const OpenResult result = source.open(data(name), *aac, error);
    if (result != expected) {
        std::fprintf(stderr, "%s : %s\n", name.c_str(), error.c_str());
    }
    CHECK(result == expected);
    return source.info();
}

void testInformation() {
    CHECK(formatLabel(info("hd.flac")) == "FLAC 24/192");
    CHECK(formatLabel(info("sinus1.flac")) == "FLAC 16/44.1");
    CHECK(formatLabel(info("sinus1.alac.m4a")) == "ALAC 16/44.1");
    CHECK(formatLabel(info("pcm24.wav")) == "WAV 24/96");
    CHECK(formatLabel(info("sinus1.aiff")) == "AIFF 16/44.1");
    CHECK(info("sinus1.wv").codec == "WAVPACK");
    CHECK(formatLabel(info("sinus1.mp3")) == "MP3 192 kbps");
    CHECK(info("sinus1.ogg").codec == "VORBIS");
    const TrackInfo opus = info("sinus1.opus");
    CHECK(opus.codec == "OPUS" && opus.sampleRate == 48000 && opus.bits == 0);
    CHECK(std::fabs(info("sinus1.wav").duration - 0.7) < 0.001);
}

void testChannels() {
    {   // Mono : la même voie des deux côtés, au même niveau (EF-FMT-03)
        Rig rig;
        rig.playAll(files({"mono.flac"}));
        CHECK(rig.frames() == 17640);
        CHECK(residual(rig, 0, rig.frames()) < 0.0001);
        bool same = true;
        for (size_t i = 0; i < rig.frames(); ++i) {
            same = same && rig.sound[i * 2] == rig.sound[i * 2 + 1];
        }
        CHECK(same);
    }
    {   // 5.1 : le canal central se retrouve des deux côtés après mixage
        Rig rig;
        rig.playAll(files({"multicanal.flac"}));
        CHECK(rig.frames() == 17640);
        const double level = peak(rig, 1000, 16000);
        CHECK(level > 0.05 && level <= kAmplitude + 0.001);
        CHECK(std::fabs(rig.sound[2000] - rig.sound[2001]) < 0.0001f);
    }
    {   // 24 bits à 96 et 192 kHz, au taux natif
        Rig rig(96000);
        rig.playAll(files({"pcm24.wav"}));
        CHECK(rig.frames() == 24000);
        CHECK(residual(rig, 0, rig.frames()) < 0.00001);
        Rig high(192000);
        high.playAll(files({"hd.flac"}));
        CHECK(high.frames() == 48000);
        CHECK(residual(high, 0, high.frames()) < 0.00001);
    }
}

void testInvalid() {
    info("corrompu.mp3", OpenResult::Unreadable);
    info("corrompu.flac", OpenResult::Unreadable);
    info("absent.mp3", OpenResult::Unreadable);
    info("sans_audio.mp4", OpenResult::NoAudio);
    // Une liste de lecture déguisée ne fait rien lire ailleurs (ENF-16)
    info("liste.mp3", OpenResult::Unreadable);
}

// La fréquence des paliers change à chaque seconde : le changement doit tomber
// à moins de 100 ms de sa place après un déplacement (EF-FMT-05)
void checkSeek(const std::string& name, unsigned rate,
               std::unique_ptr<cdpaac::AacDecoderChain> aac = noAac()) {
    Rig rig(rate, Rig::defaults(), std::move(aac));
    rig.engine->play(files({name}), 0, 4.75);
    rig.sync();
    rig.pump(rate / 2);
    const size_t window = rate / 25;   // 40 ms
    double change = -1;
    for (size_t at = 0; at + window <= rig.frames(); at += rate / 200) {
        if (frequency(rig, at, window) > 750.0) {
            change = static_cast<double>(at + window / 2) / rate;
            break;
        }
    }
    const double before = frequency(rig, 0, rate / 10);
    const double after = frequency(rig, rate * 2 / 5, rate / 10);
    std::printf("  %-16s : %.0f Hz puis %.0f Hz, changement a %.3f s (attendu 0,250)\n",
                name.c_str(), before, after, change);
    CHECK(std::fabs(before - 700) < 10 && std::fabs(after - 800) < 10);
    CHECK(std::fabs(change - 0.25) <= 0.1);
}

void testSeek() {
    checkSeek("paliers_vbr.mp3", 44100);
    checkSeek("paliers.flac", 44100);
    checkSeek("paliers.opus", 48000);
    checkSeek("paliers.ogg", 44100);
}

// Un fichier Vorbis de plusieurs pages est rendu en entier, ni plus ni moins,
// et le reste après un déplacement
void testVorbisLength() {
    Rig whole;
    whole.playAll(files({"paliers.ogg"}));
    CHECK(whole.frames() == 12 * 44100);
    Rig end;
    end.engine->play(files({"paliers.ogg"}), 0, 10.0);
    end.sync();
    end.pump(44100 * 60);
    CHECK(end.ended());
    std::printf("  paliers.ogg : %zu trames en entier, %zu depuis 10 s\n", whole.frames(),
                end.frames());
    CHECK(std::llabs(static_cast<long long>(end.frames()) - 2 * 44100) <= 4410);
}

double level(const std::string& name, unsigned rate, ReplayGainMode mode, float preamp) {
    EngineOptions options = Rig::defaults();
    options.replayGain.mode = mode;
    options.replayGain.preampDb = preamp;
    Rig rig(rate, options);
    rig.playAll(files({name}));
    double sum = 0;
    const size_t from = 2048, to = rig.frames() - 2048;
    for (size_t i = from; i < to; ++i) {
        sum += static_cast<double>(rig.left(i)) * rig.left(i);
    }
    CHECK(peak(rig, 0, rig.frames()) <= 1.0);
    return 10 * std::log10(sum / static_cast<double>(to - from));
}

// Niveau mesuré à ±0,1 dB du gain attendu, crête de sortie au plus 1 (§12). La
// référence est le même fichier lu sans gain : ce que l'encodage avec perte
// change au niveau n'est pas compté
void checkLevel(const std::string& name, unsigned rate, ReplayGainMode mode, float preamp,
                double expectedDb) {
    const double measured = level(name, rate, mode, preamp) -
                            level(name, rate, ReplayGainMode::Off, 0);
    std::printf("  %-10s : gain mesure %+.3f dB, attendu %+.3f\n", name.c_str(), measured,
                expectedDb);
    CHECK(std::fabs(measured - expectedDb) <= 0.1);
}

void testReplayGain() {
    checkLevel("rg.flac", 44100, ReplayGainMode::Track, 0, -6.5);
    // Album : +20 dB plafonné par la crête annoncée de 0,5, soit +6,02 dB
    checkLevel("rg.flac", 44100, ReplayGainMode::Album, 0, 20 * std::log10(2.0));
    checkLevel("rg.flac", 44100, ReplayGainMode::Track, 3, -3.5);
    checkLevel("rg.flac", 44100, ReplayGainMode::Off, 3, 0);
    checkLevel("rg.mp3", 44100, ReplayGainMode::Track, 0, -6.5);
    checkLevel("rg.opus", 48000, ReplayGainMode::Track, 0, -6.0);
    checkLevel("rg.opus", 48000, ReplayGainMode::Album, 0, 0.0);
    // Sans étiquette : -6 dB
    checkLevel("sinus1.flac", 44100, ReplayGainMode::Auto, 0, -6.0);

    // Le gain change exactement à la frontière des pistes
    EngineOptions options = Rig::defaults();
    options.replayGain.mode = ReplayGainMode::Track;
    Rig rig(44100, options);
    rig.playAll(files({"rg.flac", "mono.flac"}));
    const float first = static_cast<float>(std::pow(10.0, -6.5 / 20));
    const float second = static_cast<float>(std::pow(10.0, -6.0 / 20));
    for (size_t i = 17640 - 50; i < 17640 + 50; ++i) {
        const double expected = tone(i % 17640, 44100) * (i < 17640 ? first : second);
        CHECK(std::fabs(rig.left(i) - expected) < 0.0002);
    }
}

// ------------------------------------------------------------------ AAC
// Décalage entre le son décodé et le signal d'origine, par corrélation autour
// d'un changement de fréquence
int measuredDelay(const std::string& decoder) {
    Rig rig(44100, Rig::defaults(), systemAac({decoder}));
    rig.playAll(files({"paliers.m4a"}));
    const auto original = [](double n) {
        const double hz = 300 + 100 * std::floor(n / 44100);
        return kAmplitude * std::sin(2 * kPi * hz * n / 44100);
    };
    int best = 0;
    double bestError = 1e30;
    for (int lag = -3000; lag <= 3000; ++lag) {
        double error = 0;
        for (int n = 3 * 44100 - 3000; n < 3 * 44100 + 3000; ++n) {
            const size_t at = static_cast<size_t>(n + lag);
            const double d = at < rig.frames() ? rig.left(at) - original(n) : 1.0;
            error += d * d;
        }
        if (error < bestError) {
            bestError = error;
            best = lag;
        }
    }
    CHECK(rig.frames() == 12 * 44100);
    return best;
}

int testAac() {
    int present = 0;
    for (const std::string& name : cdpaac::defaultAacOrder()) {
        const std::unique_ptr<cdpaac::IAacDecoder> decoder = cdpaac::makeAacDecoder(name, {});
        if (!decoder || !decoder->probe().available) {
            std::printf("%s : absent, non teste\n", name.c_str());
            continue;
        }
        ++present;
        std::printf("%s : %s\n", name.c_str(), decoder->probe().detail.c_str());
        const int delay = measuredDelay(name);
        std::printf("  retard mesure : %d echantillons\n", delay);
        CHECK(std::abs(delay) <= 2);
        // Liste de montage (FFmpeg) puis étiquette iTunSMPB seule
        checkGapless("sinus", "aac.m4a", 44100, 30870, 44100, systemAac({name}));
        checkGapless("itunes", "m4a", 44100, 30870, 44100, systemAac({name}));
        checkJoin("sinus", "aac.m4a", 44100, [&name] { return systemAac({name}); });
        checkSeek("paliers.m4a", 44100, systemAac({name}));
        // Flux brut : ni début ni fin exacts, mais lisible
        Rig raw(44100, Rig::defaults(), systemAac({name}));
        raw.playAll(files({"brut.aac"}));
        CHECK(raw.frames() >= 17640 && raw.frames() < 17640 + 4 * 1024);
        CHECK(raw.count(EngineEvent::Type::TrackSkipped) == 0);
        CHECK(std::fabs(frequency(raw, 4096, 8192) - kToneHz) < 3);
    }
    if (present == 0) {
        std::puts("aucun decodeur AAC : test ignore");
        return 77;
    }
    return TEST_RESULT();
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--aac") == 0) {
        return testAac();
    }
    testInformation();
    testGapless();
    testRateChange();
    testChannels();
    testInvalid();
    testSeek();
    testVorbisLength();
    testReplayGain();
    return TEST_RESULT();
}
