// Diagnostic du lecteur USB en ligne de commande (EF-INST-03). Jalon J1 :
// décodeurs, informations sur des fichiers, lecture et écriture dans un WAV
#include "usb/audio/audio_engine.h"
#include "usb/audio/offline_output.h"

#include "core/platform.h"
#include "core/platform_paths.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <thread>

#if CDP_OS_WINDOWS
  #include <windows.h>
#endif

extern "C" {
#include <libavutil/log.h>
}

using namespace cdpusb;

namespace {

void usage() {
    std::puts(
        "usb_probe : diagnostic du lecteur USB\n"
        "  --decodeurs                    décodeurs AAC trouvés\n"
        "  --infos fichier...             format, durée et ReplayGain\n"
        "  --jouer fichier...             lecture sur la sortie du système\n"
        "  --wav sortie.wav fichier...    même traitement, écrit dans un WAV\n"
        "Options :\n"
        "  --replaygain auto|piste|album|arret   (défaut : auto)\n"
        "  --volume 0..100                (défaut : 80 en lecture, 100 pour le WAV)\n"
        "  --depuis secondes              position de départ\n"
        "  --secondes n                   durée maximale de lecture\n"
        "  --taux hertz                   fréquence du WAV (défaut : 48000)\n"
        "  --peripherique nom             sortie ALSA (Linux)");
}

const char* reason(OpenResult result) {
    switch (result) {
        case OpenResult::Unreadable: return "ILLISIBLE";
        case OpenResult::NoAudio: return "AUCUNE PISTE AUDIO";
        case OpenResult::NoAacDecoder: return "DÉCODEUR AAC ABSENT";
        case OpenResult::Ok: break;
    }
    return "";
}

std::unique_ptr<cdpaac::AacDecoderChain> aacChain() {
    return std::make_unique<cdpaac::AacDecoderChain>(
        cdpaac::AacDecoderChain::system({}, {}));
}

int decoders() {
    for (const cdpaac::AacDecoderChain::Report& report : aacChain()->report()) {
        std::printf("%-16s %s : %s\n", report.name.c_str(),
                    report.probe.available ? "present" : "absent",
                    report.probe.detail.c_str());
    }
    return 0;
}

int information(const std::vector<std::filesystem::path>& files) {
    auto chain = aacChain();
    int unreadable = 0;
    for (const std::filesystem::path& file : files) {
        TrackSource source;
        std::string error;
        const OpenResult result = source.open(file, *chain, error);
        std::printf("%s\n", cdp::pathToUtf8(file).c_str());
        if (result != OpenResult::Ok) {
            std::printf("  %s : %s\n", reason(result), error.c_str());
            ++unreadable;
            continue;
        }
        const TrackInfo& info = source.info();
        std::printf("  %s, %d Hz, %d canaux, %.3f s%s%s\n", formatLabel(info).c_str(),
                    info.sampleRate, info.channels, info.duration,
                    info.decoder.empty() ? "" : ", décodeur ", info.decoder.c_str());
        const ReplayGainTags& rg = info.replayGain;
        if (rg.trackGainDb || rg.albumGainDb) {
            std::printf("  ReplayGain : piste %+.2f dB (crête %.3f), album %+.2f dB (crête %.3f)\n",
                        rg.trackGainDb.value_or(0), rg.trackPeak.value_or(0),
                        rg.albumGainDb.value_or(0), rg.albumPeak.value_or(0));
        }
    }
    return unreadable == 0 ? 0 : 1;
}

void little(std::ofstream& out, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out.put(static_cast<char>((value >> (8 * i)) & 0xFF));
    }
}

// WAV stéréo en flottants de 32 bits : le son tel qu'il irait à la sortie
bool writeWav(const std::filesystem::path& file, const std::vector<float>& samples,
              unsigned rate) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    const uint32_t bytes = static_cast<uint32_t>(samples.size() * sizeof(float));
    out.write("RIFF", 4);
    little(out, 36 + bytes, 4);
    out.write("WAVEfmt ", 8);
    little(out, 16, 4);
    little(out, 3, 2);
    little(out, 2, 2);
    little(out, rate, 4);
    little(out, rate * 8, 4);
    little(out, 8, 2);
    little(out, 32, 2);
    out.write("data", 4);
    little(out, bytes, 4);
    out.write(reinterpret_cast<const char*>(samples.data()), bytes);
    return static_cast<bool>(out);
}

struct Options {
    ReplayGainSettings replayGain;
    int volume{-1};
    double from{0};
    double seconds{0};
    unsigned rate{cdp::kDefaultPcmRate};
    std::string device{"default"};
};

bool printEvents(AudioEngine& engine, const std::vector<std::filesystem::path>& files) {
    bool running = true;
    for (const EngineEvent& event : engine.takeEvents()) {
        const std::string name =
            event.index < files.size() ? cdp::pathToUtf8(files[event.index].filename()) : "";
        switch (event.type) {
            case EngineEvent::Type::TrackStarted:
                std::printf("> %s\n", name.c_str());
                break;
            case EngineEvent::Type::TrackSkipped:
                std::printf("! %s : %s (%s)\n", name.c_str(), reason(event.reason),
                            event.message.c_str());
                break;
            case EngineEvent::Type::Failed:
                std::printf("! %s\n", event.message.c_str());
                running = false;
                break;
            case EngineEvent::Type::Finished:
                running = false;
                break;
        }
    }
    std::fflush(stdout);
    return running;
}

int render(const std::filesystem::path& target, const std::vector<std::filesystem::path>& files,
           const Options& options) {
    auto state = std::make_shared<OfflineOutput::State>();
    state->rate = options.rate;
    EngineOptions engineOptions;
    engineOptions.replayGain = options.replayGain;
    engineOptions.volume = options.volume < 0 ? 100 : options.volume;
    AudioEngine engine(std::make_unique<OfflineOutput>(state), aacChain(), engineOptions);
    engine.play(files, 0, options.from);
    std::vector<float> sound;
    const size_t limit = options.seconds > 0
                             ? static_cast<size_t>(options.seconds * options.rate) * 2
                             : static_cast<size_t>(options.rate) * 2 * 3600;
    bool running = true;
    engine.sync(10000);
    while (running && sound.size() < limit) {
        state->pull(0, sound);
        const size_t frames = engine.renderableFrames(1024);
        if (frames > 0) {
            state->pull(frames, sound);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        running = printEvents(engine, files);
    }
    if (!writeWav(target, sound, options.rate)) {
        std::puts("écriture impossible");
        return 1;
    }
    std::printf("%s : %.3f s à %u Hz\n", cdp::pathToUtf8(target).c_str(),
                static_cast<double>(sound.size() / 2) / options.rate, options.rate);
    return sound.empty() ? 1 : 0;
}

int listen(const std::vector<std::filesystem::path>& files, const Options& options) {
    EngineOptions engineOptions;
    engineOptions.replayGain = options.replayGain;
    engineOptions.volume = options.volume < 0 ? 80 : options.volume;
    AudioEngine engine(cdp::makeDevicePcmOutput(options.device), aacChain(), engineOptions);
    engine.play(files, 0, options.from);
    engine.sync(10000);
    const auto start = std::chrono::steady_clock::now();
    int ticks = 0;
    while (printEvents(engine, files)) {
        const EngineStatus status = engine.status();
        if (++ticks % 10 == 0) {
            std::printf("  %2d:%02d / %.0f s  %s  sortie %u Hz  manques %u\n",
                        static_cast<int>(status.position) / 60,
                        static_cast<int>(status.position) % 60, status.info.duration,
                        formatLabel(status.info).c_str(), status.outputRate, status.underruns);
        }
        const std::chrono::duration<double> elapsed = std::chrono::steady_clock::now() - start;
        if (options.seconds > 0 && elapsed.count() >= options.seconds) {
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    const unsigned underruns = engine.status().underruns;
    const bool released = engine.release(3000);
    std::printf("sortie %s ; manques : %u\n", released ? "libérée" : "non libérée à temps",
                underruns);
    return released ? 0 : 1;
}

int run(const std::vector<std::filesystem::path>& arguments) {
    Options options;
    std::string command;
    std::filesystem::path target;
    std::vector<std::filesystem::path> files;
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::string argument = cdp::pathToUtf8(arguments[i]);
        const auto value = [&]() -> std::string {
            return i + 1 < arguments.size() ? cdp::pathToUtf8(arguments[++i]) : std::string();
        };
        if (argument == "--decodeurs" || argument == "--infos" || argument == "--jouer") {
            command = argument;
        } else if (argument == "--wav" && i + 1 < arguments.size()) {
            command = argument;
            target = arguments[++i];
        } else if (argument == "--replaygain") {
            if (!parseReplayGainMode(value(), options.replayGain.mode)) {
                std::puts("--replaygain : auto, piste, album ou arret attendu");
                return 2;
            }
        } else if (argument == "--volume") {
            options.volume = std::clamp(std::atoi(value().c_str()), 0, 100);
        } else if (argument == "--depuis") {
            options.from = std::max(0.0, std::atof(value().c_str()));
        } else if (argument == "--secondes") {
            options.seconds = std::max(0.0, std::atof(value().c_str()));
        } else if (argument == "--taux") {
            options.rate = static_cast<unsigned>(
                std::clamp(std::atoi(value().c_str()), 8000, 384000));
        } else if (argument == "--peripherique") {
            options.device = value();
        } else if (argument.rfind("--", 0) == 0) {
            usage();
            return argument == "--help" ? 0 : 2;
        } else {
            files.push_back(arguments[i]);
        }
    }
    if (command == "--decodeurs") {
        return decoders();
    }
    if (command.empty() || files.empty()) {
        usage();
        return 2;
    }
    if (command == "--infos") {
        return information(files);
    }
    return command == "--wav" ? render(target, files, options) : listen(files, options);
}

} // namespace

#if CDP_OS_WINDOWS
int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
#else
int main(int argc, char** argv) {
#endif
    av_log_set_level(AV_LOG_ERROR);
    const std::vector<std::filesystem::path> arguments(argv + 1, argv + argc);
    return run(arguments);
}
