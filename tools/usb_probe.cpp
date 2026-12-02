// Diagnostic du lecteur USB en ligne de commande (EF-INST-03). Jalon J1 :
// décodeurs, informations sur des fichiers, lecture et écriture dans un WAV.
// Jalon J2 : scan d'un dossier, métadonnées résolues, ordre de lecture
#include "usb/audio/audio_engine.h"
#include "usb/audio/offline_output.h"
#include "usb/library/library_index.h"
#include "usb/library/scanner.h"
#include "usb/library/text.h"
#include "usb/playback/play_queue.h"
#include "usb/sources/folder_picker.h"
#include "usb/sources/source_manager.h"
#include "usb/store/store.h"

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
        "  --scan dossier                 scanne un dossier : artistes, albums, pistes\n"
        "  --cles                         clés USB et clés virtuelles (usb.json)\n"
        "Options des clés :\n"
        "  --surveiller secondes          signale insertions, retraits, coupures réseau\n"
        "  --ajouter dossier              crée une clé virtuelle (8 au plus)\n"
        "  --retirer identifiant          retire une clé virtuelle (index et reprise compris)\n"
        "  --choisir                      ouvre le sélecteur de dossier du système\n"
        "Options du scan :\n"
        "  --detail                       champs de chaque piste, avec source et confiance\n"
        "  --base fichier.db              index en cache : un second scan ne relit que les changements\n"
        "  --cle identifiant              identifiant de la clé dans la base (défaut : probe)\n"
        "  --premier dossier              dossier relatif parcouru d'abord\n"
        "  --aleatoire pistes|albums      ordre de lecture mélangé (avec --graine n)\n"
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
        case OpenResult::NetworkStalled: return "RÉSEAU INDISPONIBLE";
        case OpenResult::Ok: break;
    }
    return "";
}

std::unique_ptr<cdpaac::AacDecoderChain> aacChain() {
    return std::make_unique<cdpaac::AacDecoderChain>(
        cdpaac::AacDecoderChain::system({}, {}));
}

const char* sourceName(Source source) {
    switch (source) {
        case Source::Tag: return "étiquette";
        case Source::Folder: return "dossier";
        case Source::File: return "fichier";
        case Source::Fallback: return "repli";
        case Source::Coherence: return "album";
        case Source::None: break;
    }
    return "-";
}

std::string describe(const TextField& f) {
    return f.value + " [" + sourceName(f.source) + " " + std::to_string(f.confidence) + "]";
}

std::string describe(const NumberField& f) {
    return f.value > 0 ? std::to_string(f.value) + " [" + sourceName(f.source) + " " +
                             std::to_string(f.confidence) + "]"
                       : std::string("-");
}

std::string clockText(double seconds) {
    const int total = static_cast<int>(seconds + 0.5);
    char text[16];
    std::snprintf(text, sizeof(text), "%d:%02d", total / 60, total % 60);
    return text;
}

const char* kindName(UsbKey::Kind kind) {
    switch (kind) {
        case UsbKey::Kind::Physical: return "USB";
        case UsbKey::Kind::LocalFolder: return "dossier";
        case UsbKey::Kind::Network: return "réseau";
    }
    return "?";
}

const char* eventName(SourceEvent::Type type) {
    switch (type) {
        case SourceEvent::Type::KeyArrived: return "INSÉRÉE";
        case SourceEvent::Type::KeyRemoved: return "RETIRÉE";
        case SourceEvent::Type::KeyOnline: return "EN LIGNE";
        case SourceEvent::Type::KeyOffline: return "HORS LIGNE";
        case SourceEvent::Type::RemovalRequested: return "ÉJECTION DEMANDÉE";
        case SourceEvent::Type::KeyNotMounted: return "CLÉ NON MONTÉE";
        case SourceEvent::Type::KeysChanged: return "LISTE MODIFIÉE";
    }
    return "?";
}

void printKey(const UsbKey& key) {
    std::printf("  %-18s %-8s %-10s %s  (%s)\n", key.id.c_str(), kindName(key.kind),
                key.online ? "en ligne" : "hors ligne", key.label.c_str(),
                cdp::pathToUtf8(key.root).c_str());
}

struct KeyArguments {
    double watch{0};
    std::filesystem::path add;
    std::string remove;
    bool choose{false};
};

// Clés physiques et virtuelles, avec les réglages de l'utilisateur (usb.json)
int listKeys(const KeyArguments& args) {
    SourceManager manager(makeDeviceWatcher(), makeFolderProbe(), nullptr, usbSettingsFile());
    manager.start();
    if (args.choose) {
        const auto picker = makeFolderPicker();
        if (!picker->available()) {
            std::puts("aucun sélecteur de dossier sur cette machine");
        } else if (const auto folder = picker->pick("Choisir un dossier de musique")) {
            UsbKey key;
            const auto result = manager.addFolder(*folder, "", &key);
            std::printf("dossier choisi : %s -> %d\n", cdp::pathToUtf8(*folder).c_str(),
                        static_cast<int>(result));
        }
    }
    if (!args.add.empty()) {
        UsbKey key;
        switch (manager.addFolder(args.add, "", &key)) {
            case SourceManager::AddResult::Added: std::puts("clé ajoutée"); break;
            case SourceManager::AddResult::Duplicate: std::puts("déjà dans la liste"); break;
            case SourceManager::AddResult::TooMany: std::puts(SourceManager::kTooManyMessage); break;
            case SourceManager::AddResult::NotFound: std::puts("dossier introuvable"); break;
        }
    }
    if (!args.remove.empty()) {
        std::puts(manager.removeKey(args.remove) ? "clé retirée" : "clé inconnue");
    }
    // Laisse le premier contrôle de disponibilité répondre
    manager.checkNow();
    manager.takeEvents();
    std::puts("clés :");
    for (const UsbKey& key : manager.keys()) {
        printKey(key);
    }
    if (manager.keys().empty()) {
        std::puts("  (aucune)");
    }
    if (args.watch > 0) {
        std::printf("surveillance pendant %.0f s (branchez ou débranchez une clé)...\n", args.watch);
        std::fflush(stdout);
        const auto end = std::chrono::steady_clock::now() +
                         std::chrono::milliseconds(static_cast<int>(args.watch * 1000));
        while (std::chrono::steady_clock::now() < end) {
            for (const SourceEvent& event : manager.takeEvents()) {
                std::printf("%s : %s (%s)\n", eventName(event.type), event.key.label.c_str(),
                            event.key.id.c_str());
                std::fflush(stdout);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    manager.stop();
    return 0;
}

struct ScanArguments {
    bool detail{false};
    std::filesystem::path base;
    std::string key{"probe"};
    std::string first;
    std::string shuffle;
    uint64_t seed{1};
};

int scanFolder(const std::filesystem::path& root, const ScanArguments& args) {
    std::unique_ptr<Store> store;
    if (!args.base.empty()) {
        std::string error;
        store = Store::open(args.base, error);
        if (!store) {
            std::printf("base impossible à ouvrir : %s\n", error.c_str());
            return 1;
        }
    }
    LibraryIndex index;
    LibraryScanner scanner(store.get());
    ScanOptions options;
    options.keyId = args.key;
    options.keyLabel = cdp::pathToUtf8(root.filename().empty() ? root : root.filename());
    options.root = root;
    options.firstDir = args.first;
    ScanCallbacks callbacks;
    callbacks.onTracks = [&](const std::vector<IndexedTrack>& tracks) { index.apply(tracks); };
    callbacks.onRemoved = [&](const std::vector<std::string>& paths) { index.remove(paths); };
    callbacks.onProgress = [](size_t files) {
        std::fprintf(stderr, "\rLECTURE CLÉ… %zu PISTES", files);
    };
    const auto begin = std::chrono::steady_clock::now();
    const ScanStats stats = scanner.run(options, callbacks);
    std::fprintf(stderr, "\r                              \r");
    if (stats.failed) {
        std::printf("dossier illisible : %s\n", cdp::pathToUtf8(root).c_str());
        return 1;
    }
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    const auto snap = index.snapshot();
    std::printf("%zu pistes, %zu albums, %zu artistes (%.2f s)\n", snap->tracks.size(),
                snap->albums.size(), snap->artists.size(), seconds);
    std::printf("dossiers %zu ; fichiers audio %zu ; étiquettes lues %zu ; reprises de l'index %zu ; "
                "disparus %zu ; ignorés %zu\n",
                stats.folders, stats.files, stats.tagReads, stats.reused, stats.removed,
                stats.skipped);
    for (const ArtistEntry& artist : snap->artists) {
        std::printf("%s\n", artist.name.c_str());
        for (const uint32_t albumIndex : artist.albums) {
            const AlbumEntry& album = snap->albums[albumIndex];
            const std::string year = album.year > 0 ? " · " + std::to_string(album.year) : "";
            std::printf("  %s%s  (%zu pistes)\n", album.title.c_str(), year.c_str(),
                        album.tracks.size());
            for (const uint32_t t : album.tracks) {
                const ResolvedTrack& track = snap->tracks[t];
                const std::string length = track.duration > 0 ? clockText(track.duration) : "";
                if (!args.detail) {
                    const std::string disc =
                        track.disc.value > 0 ? std::to_string(track.disc.value) + "-" : "";
                    char number[16] = "--";
                    if (track.track.value > 0) {
                        std::snprintf(number, sizeof(number), "%02d", track.track.value);
                    }
                    std::printf("    %s%s  %s  %s\n", disc.c_str(), number,
                                track.title.value.c_str(), length.c_str());
                    continue;
                }
                std::printf("    %s\n", track.relPath.c_str());
                std::printf("      titre %s ; artiste %s ; artiste de l'album %s\n",
                            describe(track.title).c_str(), describe(track.artist).c_str(),
                            describe(track.albumArtist).c_str());
                std::printf("      album %s ; piste %s ; disque %s ; année %s ; durée %s\n",
                            describe(track.album).c_str(), describe(track.track).c_str(),
                            describe(track.disc).c_str(), describe(track.year).c_str(),
                            length.empty() ? "-" : length.c_str());
            }
        }
    }
    if (!args.shuffle.empty()) {
        PlayQueue queue(args.seed);
        queue.setModes(args.shuffle == "albums" ? ShuffleMode::Albums : ShuffleMode::Tracks,
                       RepeatMode::Off);
        queue.setScope(snap->scope(ScopeKind::Key, ""));
        std::printf("ordre de lecture (%s, graine %llu) :\n", args.shuffle.c_str(),
                    static_cast<unsigned long long>(args.seed));
        for (int i = 0; i < 20 && queue.current(); ++i) {
            std::printf("  %2d. %s\n", i + 1, queue.current()->path.c_str());
            if (!queue.next(PlayQueue::Advance::Manual)) {
                break;
            }
        }
    }
    return 0;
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
            case EngineEvent::Type::NetworkLost:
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
    ScanArguments scanArguments;
    KeyArguments keyArguments;
    std::string command;
    std::filesystem::path target;
    std::vector<std::filesystem::path> files;
    for (size_t i = 0; i < arguments.size(); ++i) {
        const std::string argument = cdp::pathToUtf8(arguments[i]);
        const auto value = [&]() -> std::string {
            return i + 1 < arguments.size() ? cdp::pathToUtf8(arguments[++i]) : std::string();
        };
        if (argument == "--scan" || argument == "--cles") {
            command = argument;
        } else if (argument == "--surveiller") {
            keyArguments.watch = std::max(0.0, std::atof(value().c_str()));
        } else if (argument == "--ajouter") {
            keyArguments.add = arguments[i + 1 < arguments.size() ? ++i : i];
        } else if (argument == "--retirer") {
            keyArguments.remove = value();
        } else if (argument == "--choisir") {
            keyArguments.choose = true;
        } else if (argument == "--detail") {
            scanArguments.detail = true;
        } else if (argument == "--base") {
            scanArguments.base = arguments[i + 1 < arguments.size() ? ++i : i];
        } else if (argument == "--cle") {
            scanArguments.key = value();
        } else if (argument == "--premier") {
            scanArguments.first = value();
        } else if (argument == "--aleatoire") {
            scanArguments.shuffle = value();
        } else if (argument == "--graine") {
            scanArguments.seed = static_cast<uint64_t>(std::strtoull(value().c_str(), nullptr, 10));
        } else if (argument == "--decodeurs" || argument == "--infos" || argument == "--jouer") {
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
    if (command == "--cles") {
        return listKeys(keyArguments);
    }
    if (command.empty() || files.empty()) {
        usage();
        return 2;
    }
    if (command == "--scan") {
        return scanFolder(files[0], scanArguments);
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
