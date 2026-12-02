// Chaîne de décodeurs AAC avec des décodeurs simulés, trames ADTS, puis décodage
// réel par chaque décodeur présent sur la machine (les absents sont signalés).
// Exigence couverte : EF-FMT-08
#include "test_check.h"
#include "radio_test_data.h"

#include "plugins/common/aac/aac_chain.h"

#include <cstdio>
#include <map>

using namespace cdpaac;

namespace {

struct Fake {
    bool available{true};
    unsigned profiles{kAacLc | kHeAac | kHeAacV2};
    bool opens{true};
    int opened{0};
};

class FakeDecoder : public IAacDecoder {
public:
    FakeDecoder(std::string name, Fake* state) : name_(std::move(name)), state_(state) {}
    std::string name() const override { return name_; }
    AacProbe probe() override {
        return {state_->available, state_->available ? state_->profiles : 0, "simulé"};
    }
    bool open(const AacConfig&, std::string& error) override {
        if (!state_->opens) {
            error = "refus";
            return false;
        }
        ++state_->opened;
        return true;
    }
    bool decode(const uint8_t*, size_t, PcmBlock&) override { return true; }
    bool drain(PcmBlock&) override { return true; }
    void flush() override {}
    void close() override {}

private:
    std::string name_;
    Fake* state_;
};

AacDecoderChain::Factory factory(std::map<std::string, Fake>& fakes) {
    return [&fakes](const std::string& name) -> std::unique_ptr<IAacDecoder> {
        const auto it = fakes.find(name);
        if (it == fakes.end()) {
            return nullptr;
        }
        return std::make_unique<FakeDecoder>(name, &it->second);
    };
}

std::string opened(AacDecoderChain& chain, AacProfile profile, bool* partial = nullptr) {
    AacDecoderChain::Choice choice = chain.open({}, profile);
    if (partial) {
        *partial = choice.partial;
    }
    return choice.decoder ? choice.decoder->name() : std::string();
}

void testChain() {
    {   // Ordre configuré, nom inconnu ignoré, indisponible sauté
        std::map<std::string, Fake> fakes{{"a", {}}, {"b", {}}};
        fakes["a"].available = false;
        AacDecoderChain chain({"inconnu", "a", "b", "b"}, factory(fakes));
        CHECK(chain.report().size() == 2);
        CHECK(opened(chain, kAacLc) == "b");
    }
    {   // Un décodeur complet passe avant un décodeur limité à l'AAC-LC
        std::map<std::string, Fake> fakes{{"lc", {}}, {"full", {}}};
        fakes["lc"].profiles = kAacLc;
        AacDecoderChain chain({"lc", "full"}, factory(fakes));
        bool partial = true;
        CHECK(opened(chain, kHeAac, &partial) == "full" && !partial);
        CHECK(opened(chain, kAacLc, &partial) == "lc" && !partial);
        // En dernier recours, le décodeur AAC-LC lit le HE-AAC
        chain.exclude("full");
        CHECK(opened(chain, kHeAac, &partial) == "lc" && partial);
        chain.exclude("lc");
        CHECK(opened(chain, kHeAac).empty());
        CHECK(opened(chain, kAacLc).empty());
    }
    {   // Échec à l'ouverture : le suivant, et l'échec est retenu
        std::map<std::string, Fake> fakes{{"a", {}}, {"b", {}}};
        fakes["a"].opens = false;
        AacDecoderChain chain({"a", "b"}, factory(fakes));
        CHECK(opened(chain, kAacLc) == "b");
        fakes["a"].opens = true;
        CHECK(opened(chain, kAacLc) == "b");
        CHECK(chain.report()[0].excluded);
    }
    {   // Liste entièrement inconnue : ordre par défaut du système
        const std::vector<std::string> order = defaultAacOrder();
        std::map<std::string, Fake> fakes;
        for (const std::string& name : order) {
            fakes[name] = {};
        }
        AacDecoderChain unknown({"rien"}, factory(fakes));
        CHECK(unknown.report().size() == order.size());
        AacDecoderChain defaults({}, factory(fakes));
        CHECK(opened(defaults, kAacLc) == order.front());
    }
}

void testAdts() {
    const std::vector<uint8_t> raw = silentAacRaw();
    std::vector<uint8_t> adts;
    CHECK(adtsFromRaw(silentAacConfig(), raw.data(), raw.size(), adts));
    CHECK(adts.size() == raw.size() + 7);
    int rate = 0, channels = 0;
    CHECK(parseAdtsHeader(adts.data(), adts.size(), rate, channels));
    CHECK(rate == 44100 && channels == 2);
    CHECK(!parseAdtsHeader(raw.data(), raw.size(), rate, channels));
    CHECK(!adtsFromRaw({0x12}, raw.data(), raw.size(), adts));
    CHECK(!adtsFromRaw({0xF8, 0x00}, raw.data(), raw.size(), adts));
}

void testReal() {
    const std::vector<uint8_t> raw = silentAacRaw();
    std::vector<uint8_t> adts;
    adtsFromRaw(silentAacConfig(), raw.data(), raw.size(), adts);
    for (const std::string& name : defaultAacOrder()) {
        std::unique_ptr<IAacDecoder> decoder = makeAacDecoder(name, {});
        CHECK(decoder != nullptr);
        if (!decoder) {
            continue;
        }
        const AacProbe probe = decoder->probe();
        std::printf("%-16s %s : %s\n", name.c_str(), probe.available ? "present" : "absent",
                    probe.detail.c_str());
        if (!probe.available) {
            continue;
        }
        for (const AacFraming framing : {AacFraming::Adts, AacFraming::Raw}) {
            AacConfig config;
            config.framing = framing;
            if (framing == AacFraming::Raw) {
                config.extradata = silentAacConfig();
            }
            std::string error;
            CHECK(decoder->open(config, error));
            size_t samples = 0;
            int rate = 0, channels = 0;
            bool refused = false;
            PcmBlock pcm;
            const std::vector<uint8_t>& frame = framing == AacFraming::Adts ? adts : raw;
            for (int i = 0; i < 40; ++i) {
                refused = !decoder->decode(frame.data(), frame.size(), pcm) || refused;
                if (!pcm.samples.empty()) {
                    samples += pcm.samples.size();
                    rate = pcm.sampleRate;
                    channels = pcm.channels;
                }
            }
            CHECK(!refused);
            CHECK(rate == 44100 && channels == 2);
            CHECK(samples >= 30 * 1024 * 2);
            std::printf("  %s : %zu echantillons, %d Hz, %d canaux\n",
                        framing == AacFraming::Adts ? "ADTS" : "brut", samples, rate, channels);
            decoder->close();
        }
    }
}

} // namespace

int main() {
    testChain();
    testAdts();
    testReal();
    return TEST_RESULT();
}
