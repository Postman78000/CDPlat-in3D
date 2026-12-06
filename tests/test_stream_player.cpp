// Lecteur de flux contre un serveur local : tampon, titre ICY, coupure et
// reconnexion, erreur après les essais, adresse rafraîchie, hors ligne, pause,
// AAC avec et sans décodeur
#include "test_check.h"
#include "radio_test_server.h"

#include "radio/station_directory.h"
#include "radio/stream_player.h"

#include <cstdio>
#include <functional>

using namespace webradio;

namespace {

class FakeSink : public IAudioSink {
public:
    std::atomic<long long> frames{0};
    std::atomic<int> opens{0};
    std::atomic<bool> isOpen{false};

    bool open(std::string&) override {
        if (!isOpen.exchange(true)) {
            ++opens;
        }
        return true;
    }
    bool write(const int16_t*, size_t count) override {
        std::this_thread::sleep_for(std::chrono::microseconds(count * 1000000 / kOutputRate));
        frames += static_cast<long long>(count);
        return true;
    }
    void close() override { isOpen = false; }
};

struct Log {
    std::mutex mutex;
    std::vector<StreamState> states;
    std::vector<std::string> titles;
    StreamInfo info;
    std::atomic<int> missing{0};
    std::atomic<int> refreshes{0};
    std::atomic<bool> online{true};
    std::atomic<long long> pcm{0};
    std::string refreshedUrl;
    double bufferAtLive{-1};

    int count(StreamState state) {
        std::lock_guard<std::mutex> lock(mutex);
        int total = 0;
        for (const StreamState s : states) {
            total += s == state ? 1 : 0;
        }
        return total;
    }
};

bool waitFor(const std::function<bool()>& condition, double seconds = 15) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::duration<double>(seconds);
    while (std::chrono::steady_clock::now() < end) {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return condition();
}

StreamPlayer::Callbacks callbacks(Log& log, StreamPlayer*& player) {
    StreamPlayer::Callbacks c;
    c.state = [&log, &player](StreamState s) {
        double buffer = -1;
        if (s == StreamState::Live && player) {
            buffer = player->snapshot().bufferSeconds;
        }
        std::lock_guard<std::mutex> lock(log.mutex);
        log.states.push_back(s);
        if (s == StreamState::Live && log.bufferAtLive < 0) {
            log.bufferAtLive = buffer;
        }
    };
    c.title = [&log](const std::string& title) {
        std::lock_guard<std::mutex> lock(log.mutex);
        log.titles.push_back(title);
    };
    c.info = [&log](const StreamInfo& info) {
        std::lock_guard<std::mutex> lock(log.mutex);
        log.info = info;
    };
    c.decoderMissing = [&log] { ++log.missing; };
    c.refresh = [&log](const std::string&, Station& out) {
        ++log.refreshes;
        out.uuid = "t";
        out.url = log.refreshedUrl;
        return !log.refreshedUrl.empty();
    };
    c.fetch = [](const std::string& url, std::string& content) {
        std::string error;
        return makeCurlClient()->get(url, content, error);
    };
    c.online = [&log] { return log.online.load(); };
    c.pcm = [&log](const int16_t*, size_t count) { log.pcm += static_cast<long long>(count); };
    return c;
}

Station station(const std::string& url, const std::string& uuid = "t",
                const std::string& codec = "MP3") {
    Station s;
    s.uuid = uuid;
    s.name = "Test";
    s.url = url;
    s.codec = codec;
    s.bitrate = 128;
    return s;
}

StreamPlayer::Options fast() {
    StreamPlayer::Options options;
    options.retryDelaysS = {0.2, 0.3};
    options.timeoutS = 5;
    return options;
}

} // namespace

int main() {
    TestServer server;
    AacDecoderChain aac = AacDecoderChain::system({}, {});

    {   // Lecture, titre, tampon, coupure puis reconnexion, pause et arrêt
        FakeSink sink;
        Log log;
        StreamPlayer* self = nullptr;
        StreamPlayer player(sink, aac, fast(), callbacks(log, self));
        self = &player;
        const auto begin = std::chrono::steady_clock::now();
        player.play(station(server.url("/mp3")));
        CHECK(waitFor([&] { return log.count(StreamState::Live) == 1; }));
        const double delay =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
        std::printf("premier son apres %.2f s, tampon %.2f s\n", delay, log.bufferAtLive);
        CHECK(delay < 4.0);
        CHECK(log.bufferAtLive >= 0.9);   // démarrage à 1 s de réserve
        CHECK(waitFor([&] { return sink.frames > kOutputRate; }));
        CHECK(waitFor([&] {
            std::lock_guard<std::mutex> lock(log.mutex);
            return !log.titles.empty() && log.info.sampleRate == 44100;
        }));
        {
            std::lock_guard<std::mutex> lock(log.mutex);
            CHECK(log.titles.front() == "Miles Davis - So What");
            CHECK(log.titles.size() == 1);   // un titre inchangé n'est pas répété
            CHECK(log.info.codec == "MP3" && log.info.channels == 2 && log.info.bitrate == 128);
            CHECK(log.states[0] == StreamState::Connecting);
            CHECK(log.states[1] == StreamState::Buffering);
        }
        CHECK(server.lastRequest().find("User-Agent: CDPlat-in3D-WebRadio/") != std::string::npos);
        CHECK(server.lastRequest().find("Icy-MetaData: 1") != std::string::npos);
        const StreamSnapshot live = player.snapshot();
        CHECK(live.state == StreamState::Live && live.bufferPercent > 0);
        CHECK(live.listenSeconds > 0.5);
        CHECK(log.pcm > 0);

        // Coupure du serveur : le tampon est joué, puis reconnexion
        server.refusing = true;
        ++server.cut;
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Connecting; }, 15));
        CHECK(waitFor([&] { return server.requests("/mp3") >= 6; }, 15));
        CHECK(player.snapshot().state != StreamState::Error);   // une coupure n'abandonne pas
        server.refusing = false;
        CHECK(waitFor([&] { return log.count(StreamState::Live) >= 2; }, 15));

        player.pause();
        CHECK(player.snapshot().state == StreamState::Paused);
        CHECK(player.waitReleased(5000));
        CHECK(!sink.isOpen);
        const long long paused = sink.frames;
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK(sink.frames == paused);
        const double listened = player.snapshot().listenSeconds;
        CHECK(listened > 1.0);
        player.play(station(server.url("/mp3")));   // même station : durée conservée
        CHECK(player.snapshot().listenSeconds >= listened);
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
        player.stop();
        CHECK(player.waitReleased(5000));
        CHECK(player.snapshot().state == StreamState::Stopped);
        CHECK(player.snapshot().bufferSeconds == 0);
        player.play(station(server.url("/mp3"), "autre"));
        CHECK(player.snapshot().listenSeconds < 0.5);
    }

    {   // Station injoignable : un essai, adresse de l'annuaire, puis erreur
        FakeSink sink;
        Log log;
        StreamPlayer* self = nullptr;
        StreamPlayer player(sink, aac, fast(), callbacks(log, self));
        player.play(station(server.url("/absent")));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Error; }));
        std::this_thread::sleep_for(std::chrono::milliseconds(600));
        CHECK(server.requests("/absent") == 2);
        CHECK(log.refreshes == 1);

        // Adresse à jour fournie par l'annuaire : la station repart
        log.refreshedUrl = server.url("/mp3");
        player.play(station(server.url("/absent")));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
        CHECK(log.refreshes == 2);
    }

    {   // Hors ligne : les tentatives continuent jusqu'au retour du réseau
        FakeSink sink;
        Log log;
        StreamPlayer* self = nullptr;
        StreamPlayer player(sink, aac, fast(), callbacks(log, self));
        log.online = false;
        server.refusing = true;
        player.play(station(server.url("/mp3")));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Offline; }));
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        CHECK(player.snapshot().state != StreamState::Error);
        server.refusing = false;
        log.online = true;
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
    }

    {   // Liste .pls, et adresses locales refusées
        FakeSink sink;
        Log log;
        StreamPlayer* self = nullptr;
        StreamPlayer player(sink, aac, fast(), callbacks(log, self));
        player.play(station(server.url("/liste.pls")));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
        player.play(station("file:///etc/passwd", "f"));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Error; }));
        // Changements rapprochés : seule la dernière station est jouée
        for (int i = 0; i < 20; ++i) {
            player.play(station(server.url("/mp3"), "s" + std::to_string(i)));
        }
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
    }

    {   // Volume : courbe perceptive quadratique (v/100)²
        CHECK(StreamPlayer::gainFor(0, false) == 0);
        CHECK(StreamPlayer::gainFor(80, true) == 0);
        CHECK(StreamPlayer::gainFor(100, false) > 0.999f);
        CHECK(StreamPlayer::gainFor(50, false) > 0.249f && StreamPlayer::gainFor(50, false) < 0.251f);
    }

    {   // AAC sans aucun décodeur : état dédié, une seule connexion
        FakeSink sink;
        Log log;
        StreamPlayer* self = nullptr;
        AacDecoderChain none({"rien"}, [](const std::string&) {
            return std::unique_ptr<IAacDecoder>();
        });
        StreamPlayer player(sink, none, fast(), callbacks(log, self));
        const int before = server.requests("/aac");
        player.play(station(server.url("/aac"), "a", "AAC"));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::NoDecoder; }));
        std::this_thread::sleep_for(std::chrono::milliseconds(800));
        CHECK(log.missing == 1);
        CHECK(server.requests("/aac") == before + 1);
        // Les autres formats restent lisibles
        player.play(station(server.url("/mp3")));
        CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
    }

    {   // AAC avec un décodeur de la machine, s'il y en a un
        bool present = false;
        for (const AacDecoderChain::Report& report : aac.report()) {
            present = present || report.probe.available;
        }
        if (present) {
            FakeSink sink;
            Log log;
            StreamPlayer* self = nullptr;
            StreamPlayer player(sink, aac, fast(), callbacks(log, self));
            player.play(station(server.url("/aac"), "a", "AAC"));
            CHECK(waitFor([&] { return player.snapshot().state == StreamState::Live; }));
            CHECK(waitFor([&] { return sink.frames > kOutputRate; }));
            std::lock_guard<std::mutex> lock(log.mutex);
            CHECK(log.info.codec == "AAC" && log.info.sampleRate == 44100);
        } else {
            std::printf("aucun decodeur AAC : lecture AAC non verifiee\n");
        }
    }

    return TEST_RESULT();
}
