// Diagnostic du tuner en ligne de commande : décodeurs AAC, réseau, annuaire et
// écoute d'une station
#include "radio/files.h"
#include "radio/network_status.h"
#include "radio/station_directory.h"
#include "radio/stream_player.h"
#include "radio/text.h"
#include "core/platform.h"
#include "core/platform_paths.h"

#if CDP_OS_WINDOWS
  #include <windows.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace webradio;

namespace {

// Sortie muette qui consomme le son au rythme réel (--muet)
class SilentSink : public IAudioSink {
public:
    bool open(std::string&) override { return true; }
    bool write(const int16_t*, size_t count) override {
        std::this_thread::sleep_for(std::chrono::microseconds(count * 1000000 / kOutputRate));
        return true;
    }
    void close() override {}
};

void usage() {
    std::printf(
        "Usage : webradio_probe [options]\n"
        "  --decodeurs            décodeurs AAC présents et ordre d'essai\n"
        "  --reseau               liaison réseau et qualité du Wi-Fi\n"
        "  --pays CODE            bande des stations d'un pays (ex. FR)\n"
        "  --ecouter N|ADRESSE    écoute la station N de la bande, ou une adresse\n"
        "  --secondes N           durée de l'écoute (20 par défaut)\n"
        "  --muet                 aucun son : états, titre et tampon seulement\n"
        "  --codec NOM            codec d'une adresse (« AAC+ » active le HE-AAC)\n"
        "  --ordre-aac LISTE      ex. ffmpeg,mediafoundation\n"
        "  --ffmpeg-aac DOSSIER   dossier d'un FFmpeg complet (Windows)\n");
}

} // namespace

int main(int argc, char* argv[]) {
#if CDP_OS_WINDOWS
    SetConsoleOutputCP(CP_UTF8);
#endif
    bool decoders = false, network = false, mute = false;
    std::string country, listen, codec = "MP3";
    int duration = 20;
    InstallChoices choices;
    {
        std::string content;
        if (readFile(installedRadioFile(cdp::executableDir()), content)) {
            choices = parseInstallChoices(content);
        }
    }
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        const auto value = [&]() -> std::string {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "valeur manquante après %s\n", argument.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (argument == "--decodeurs") {
            decoders = true;
        } else if (argument == "--reseau") {
            network = true;
        } else if (argument == "--muet") {
            mute = true;
        } else if (argument == "--pays") {
            country = value();
        } else if (argument == "--ecouter") {
            listen = value();
        } else if (argument == "--codec") {
            codec = value();
        } else if (argument == "--secondes") {
            duration = std::atoi(value().c_str());
        } else if (argument == "--ordre-aac") {
            choices.aacDecoders = parseInstallChoices("decodeurs_aac=" + value()).aacDecoders;
        } else if (argument == "--ffmpeg-aac") {
            choices.ffmpegAacDir = value();
        } else {
            usage();
            return argument == "--aide" || argument == "--help" ? 0 : 2;
        }
    }
    if (!decoders && !network && country.empty() && listen.empty()) {
        usage();
        return 2;
    }

    AacDecoderChain aac =
        AacDecoderChain::system(choices.aacDecoders, {choices.ffmpegAacDir});
    if (decoders) {
        std::string retained;
        std::printf("Décodeurs AAC, dans l'ordre d'essai :\n");
        for (const AacDecoderChain::Report& report : aac.report()) {
            std::string profiles;
            if (report.probe.profiles & kAacLc) profiles += " AAC-LC";
            if (report.probe.profiles & kHeAac) profiles += " HE-AAC";
            if (report.probe.profiles & kHeAacV2) profiles += " HE-AACv2";
            std::printf("  %-16s %-8s%s  (%s)\n", report.name.c_str(),
                        report.probe.available ? "présent" : "absent", profiles.c_str(),
                        report.probe.detail.c_str());
            if (retained.empty() && report.probe.available) {
                retained = report.name;
            }
        }
        std::printf("Retenu : %s\n", retained.empty() ? "aucun" : retained.c_str());
    }
    if (network) {
        const NetworkInfo info = queryNetwork();
        std::printf("Réseau : %s", linkName(info.type).c_str());
        if (info.wifiPercent >= 0) {
            std::printf(", signal %d %%", info.wifiPercent);
        }
        std::printf("\n");
    }

    const EngineConfig config;
    const std::unique_ptr<IHttpClient> http = makeCurlClient();
    StationDirectory directory(*http, cdp::cacheDir() / "webradio", config);
    Band band;
    if (!country.empty()) {
        std::string error;
        const Source source = directory.band(country, band, error);
        if (source == Source::None) {
            std::fprintf(stderr, "Annuaire indisponible : %s\n", error.c_str());
            return 1;
        }
        std::printf("%d stations (%s)%s\n", band.size(), country.c_str(),
                    source == Source::Network ? "" : " depuis le cache");
        for (int i = 0; i < band.size(); ++i) {
            const Station& s = band.stations[i];
            std::printf("%3d  %-10s %-5s %4d kbps  %s\n", i + 1, s.genre.c_str(),
                        s.codec.c_str(), s.bitrate, s.name.c_str());
        }
    }
    if (listen.empty()) {
        return 0;
    }

    Station station;
    const int number = std::atoi(listen.c_str());
    if (number >= 1 && number <= band.size()) {
        station = band.stations[number - 1];
    } else {
        station.uuid = "adresse";
        station.name = listen;
        station.url = listen;
        station.codec = codec;
    }
    std::unique_ptr<IAudioSink> sink;
    if (mute) {
        sink = std::make_unique<SilentSink>();
    } else {
        sink = makeDeviceSink();
    }
    StreamPlayer::Callbacks callbacks;
    callbacks.state = [](StreamState state) {
        std::printf("état    : %s\n", streamStateText(state));
    };
    callbacks.title = [](const std::string& title) {
        std::printf("titre   : %s\n", formatTitle(title).c_str());
    };
    callbacks.info = [](const StreamInfo& info) {
        std::printf("format  : %s %d kbps, %d Hz, %d canaux\n", info.codec.c_str(), info.bitrate,
                    info.sampleRate, info.channels);
    };
    callbacks.decoderMissing = [] {
        std::printf("Aucun décodeur AAC sur cette machine (voir --decodeurs).\n");
    };
    callbacks.fetch = [&http](const std::string& url, std::string& content) {
        std::string error;
        return http->get(url, content, error, 10, 64 * 1024);
    };
    callbacks.refresh = [&directory](const std::string& uuid, Station& out) {
        std::string error;
        return directory.refresh(uuid, out, error);
    };
    callbacks.online = [] { return queryNetwork().online(); };

    StreamPlayer::Options options;
    options.bufferStartS = config.bufferStartS;
    options.bufferCapacityS = config.bufferCapacityS;
    StreamPlayer player(*sink, aac, options, callbacks);
    player.setVolume(60);
    std::printf("station : %s\n", station.name.c_str());
    player.play(station);
    for (int second = 0; second < duration; ++second) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        const StreamSnapshot s = player.snapshot();
        std::printf("tampon %3d %%  qualité %.2f  sous-alimentations %d  écoute %.0f s\n",
                    s.bufferPercent,
                    receptionQuality(s.state == StreamState::Live, s.bufferSeconds, s.rateRatio,
                                     s.underruns),
                    s.underruns, s.listenSeconds);
        std::fflush(stdout);
    }
    const StreamState final = player.snapshot().state;
    player.stop();
    return final == StreamState::Error || final == StreamState::NoDecoder ? 1 : 0;
}
