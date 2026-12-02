// Lecteur d'E/S tamponné : lecture en avance, déplacements, délai d'attente, annulation,
// fil d'E/S bloqué abandonné. Exigences couvertes : §3.4, EF-SRC-04, EF-SRC-08

#include "test_check.h"
#include "usb_io_support.h"

#include <cstdio>
#include <fstream>
#include <random>

using namespace cdpusb;
using namespace usbtest;

namespace {

constexpr int kSeekSet = 0;
constexpr int kSeekCur = 1;
constexpr int kSeekEnd = 2;

IoPolicy policy(size_t block, size_t prefetch, int stallMs = 300) {
    IoPolicy p;
    p.blockBytes = block;
    p.prefetchBytes = prefetch;
    p.stallTimeoutMs = stallMs;
    p.openTimeoutMs = 400;
    return p;
}

std::unique_ptr<BufferedReader> make(const std::shared_ptr<Gate>& gate,
                                     const std::shared_ptr<std::vector<uint8_t>>& data,
                                     const IoPolicy& p, std::shared_ptr<IoCancel> cancel = nullptr) {
    return std::make_unique<BufferedReader>(std::make_unique<GateBackend>(gate, data), p, cancel);
}

// Lit `count` octets en plusieurs appels
bool readExactly(BufferedReader& reader, uint8_t* out, size_t count) {
    size_t done = 0;
    while (done < count) {
        int got = 0;
        if (reader.read(out + done, static_cast<int>(std::min<size_t>(count - done, 10000)), got) !=
            BufferedReader::Status::Ok) {
            return false;
        }
        done += static_cast<size_t>(got);
    }
    return true;
}

void testSequential() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(1000000);
    auto reader = make(gate, data, policy(65536, 262144));
    CHECK(reader->open());
    CHECK(reader->size() == 1000000);
    std::vector<uint8_t> out(data->size());
    CHECK(readExactly(*reader, out.data(), out.size()));
    CHECK(out == *data);
    int got = 0;
    CHECK(reader->read(out.data(), 100, got) == BufferedReader::Status::Eof);
    CHECK(got == 0);
    CHECK(reader->position() == 1000000);
}

void testReadAhead() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(2000000);
    auto reader = make(gate, data, policy(65536, 262144));
    CHECK(reader->open());
    // Sans que personne ne lise, le fil d'E/S remplit la file jusqu'à sa limite
    CHECK(waitUntil([&] { return reader->buffered() >= 262144; }));
    CHECK(reader->buffered() <= 262144 + 65536);
    const int reads = gate->reads;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    CHECK(gate->reads == reads);                       // file pleine : plus de lecture
    // Une lecture libère de la place, le fil d'E/S reprend
    uint8_t byte[65536];
    CHECK(readExactly(*reader, byte, sizeof(byte)));
    CHECK(waitUntil([&] { return gate->reads > reads; }));
}

void testSeek() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(1000000);
    auto reader = make(gate, data, policy(65536, 1000000));
    CHECK(reader->open());
    CHECK(waitUntil([&] { return reader->buffered() >= 1000000; }));
    const int seeksBefore = gate->seeks;
    uint8_t out[1000];
    // Dans ce qui est déjà lu : aucun déplacement du fichier
    CHECK(reader->seek(500000, kSeekSet) == 500000);
    CHECK(readExactly(*reader, out, sizeof(out)));
    CHECK(std::memcmp(out, data->data() + 500000, sizeof(out)) == 0);
    CHECK(reader->seek(100, kSeekCur) == 501100);
    CHECK(readExactly(*reader, out, sizeof(out)));
    CHECK(std::memcmp(out, data->data() + 501100, sizeof(out)) == 0);
    CHECK(gate->seeks == seeksBefore);
    // En arrière, hors de la file : le fichier se déplace
    CHECK(reader->seek(10, kSeekSet) == 10);
    CHECK(readExactly(*reader, out, sizeof(out)));
    CHECK(std::memcmp(out, data->data() + 10, sizeof(out)) == 0);
    CHECK(gate->seeks > seeksBefore);
    // Depuis la fin
    CHECK(reader->seek(-1000, kSeekEnd) == 999000);
    CHECK(readExactly(*reader, out, sizeof(out)));
    CHECK(std::memcmp(out, data->data() + 999000, sizeof(out)) == 0);
    int got = 0;
    CHECK(reader->read(out, 10, got) == BufferedReader::Status::Eof);
    // Au-delà de la fin et avant le début
    CHECK(reader->seek(2000000, kSeekSet) == 2000000);
    CHECK(reader->read(out, 10, got) == BufferedReader::Status::Eof);
    CHECK(reader->seek(-5, kSeekSet) < 0);
    // Retour au milieu après la fin
    CHECK(reader->seek(250000, kSeekSet) == 250000);
    CHECK(readExactly(*reader, out, sizeof(out)));
    CHECK(std::memcmp(out, data->data() + 250000, sizeof(out)) == 0);
}

void testRandomSeeks() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(3000000);
    auto reader = make(gate, data, policy(8192, 200000));
    CHECK(reader->open());
    std::mt19937 random(7);
    std::vector<uint8_t> out(5000);
    int failures = 0;
    for (int i = 0; i < 1500; ++i) {
        const size_t position = random() % (data->size() - out.size());
        reader->seek(static_cast<int64_t>(position), kSeekSet);
        const size_t length = 1 + random() % out.size();
        if (!readExactly(*reader, out.data(), length) ||
            std::memcmp(out.data(), data->data() + position, length) != 0) {
            ++failures;
        }
    }
    CHECK(failures == 0);
}

void testStallAndRecovery() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(2000000);
    auto reader = make(gate, data, policy(65536, 262144, 250));
    CHECK(reader->open());
    CHECK(waitUntil([&] { return reader->buffered() >= 262144; }));
    gate->blockReads(true);
    // Une coupure de la lecture n'empêche pas de consommer ce qui est déjà en file
    // (c'est ce qui rend une courte coupure inaudible)
    std::vector<uint8_t> out(262144);
    const auto begin = std::chrono::steady_clock::now();
    CHECK(readExactly(*reader, out.data(), 262144));
    CHECK(std::memcmp(out.data(), data->data(), out.size()) == 0);
    CHECK(secondsSince(begin) < 0.2);
    // La file vide, la lecture est dite bloquée après le délai
    int got = 0;
    const auto waiting = std::chrono::steady_clock::now();
    CHECK(reader->read(out.data(), 1000, got) == BufferedReader::Status::Stalled);
    const double waited = secondsSince(waiting);
    CHECK(waited >= 0.2 && waited < 1.0);
    CHECK(reader->stalled());
    // La liaison revient : la lecture reprend là où elle en était
    gate->blockReads(false);
    CHECK(readExactly(*reader, out.data(), 100000));
    CHECK(std::memcmp(out.data(), data->data() + 262144, 100000) == 0);
    CHECK(!reader->stalled());
}

void testCancel() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(1000000);
    auto cancel = std::make_shared<IoCancel>();
    auto reader = make(gate, data, policy(65536, 65536, 30000), cancel);
    CHECK(reader->open());
    CHECK(waitUntil([&] { return reader->buffered() >= 65536; }));
    gate->blockReads(true);
    std::vector<uint8_t> out(65536);
    CHECK(readExactly(*reader, out.data(), out.size()));
    std::thread([cancel] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        cancel->cancelled = true;
    }).detach();
    int got = 0;
    const auto begin = std::chrono::steady_clock::now();
    CHECK(reader->read(out.data(), 100, got) == BufferedReader::Status::Error);
    CHECK(secondsSince(begin) < 0.5);                  // pas les 30 s du délai
    CHECK(!reader->stalled());
    gate->releaseAll();
}

void testAbandon() {
    auto gate = std::make_shared<Gate>();
    auto data = patternBytes(1000000);
    auto reader = make(gate, data, policy(65536, 65536));
    CHECK(reader->open());
    CHECK(waitUntil([&] { return reader->buffered() >= 65536; }));
    gate->blockReads(true);
    // Libère de la place : le fil d'E/S veut lire, et reste coincé dans le système
    std::vector<uint8_t> out(65536);
    CHECK(readExactly(*reader, out.data(), out.size()));
    CHECK(waitUntil([&] { return gate->inBlockedRead.load(); }));
    // Le fil d'E/S est bloqué dans le système : la destruction ne l'attend pas
    const auto begin = std::chrono::steady_clock::now();
    reader.reset();
    const double took = secondsSince(begin);
    CHECK(took < 1.0);
    std::printf("destruction avec un fil d'E/S bloqué : %.0f ms\n", took * 1000);
    CHECK(!gate->closed);                              // il tient encore le fichier
    // Quand le système le libère, il se termine seul et ferme le fichier
    gate->releaseAll();
    CHECK(waitUntil([&] { return gate->closed.load(); }));
}

void testOpenTimeout() {
    auto gate = std::make_shared<Gate>();
    gate->blockOpen(true);
    auto data = patternBytes(1000);
    auto reader = make(gate, data, policy(4096, 4096));
    const auto begin = std::chrono::steady_clock::now();
    CHECK(!reader->open());
    CHECK(reader->stalled());
    const double waited = secondsSince(begin);
    CHECK(waited >= 0.3 && waited < 2.0);
    reader.reset();
    gate->releaseAll();
    CHECK(waitUntil([&] { return gate->closed.load(); }));
}

void testErrors() {
    auto gate = std::make_shared<Gate>();
    gate->failAt = 100000;
    auto data = patternBytes(1000000);
    auto reader = make(gate, data, policy(16384, 65536));
    CHECK(reader->open());
    std::vector<uint8_t> out(300000);
    size_t done = 0;
    BufferedReader::Status status = BufferedReader::Status::Ok;
    while (status == BufferedReader::Status::Ok && done < out.size()) {
        int got = 0;
        status = reader->read(out.data() + done, 10000, got);
        done += static_cast<size_t>(got);
    }
    CHECK(status == BufferedReader::Status::Error);
    CHECK(done >= 98304 && done <= 131072);            // les blocs lus avant la panne
    CHECK(!reader->stalled());                         // une panne n'est pas un délai
}

void testRealFile() {
    const std::filesystem::path file = std::filesystem::path(CDP_TEST_DATA) / "sinus1.flac";
    std::ifstream in(file, std::ios::binary);
    std::vector<uint8_t> expected((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(!expected.empty());
    BufferedReader reader(makeFileBackend(file), policy(4096, 8192), nullptr);
    CHECK(reader.open());
    CHECK(reader.size() == static_cast<int64_t>(expected.size()));
    std::vector<uint8_t> out(expected.size());
    CHECK(readExactly(reader, out.data(), out.size()));
    CHECK(out == expected);
    CHECK(reader.seek(100, kSeekSet) == 100);
    uint8_t byte = 0;
    CHECK(readExactly(reader, &byte, 1) && byte == expected[100]);

    BufferedReader missing(makeFileBackend(file.parent_path() / "absent.flac"), policy(4096, 8192), nullptr);
    CHECK(!missing.open());
    CHECK(!missing.stalled());
}

// L'avance d'un partage réseau couvre plus de 10 s du format le plus lourd (EF-SRC-08)
void testNetworkPolicy() {
    const IoPolicy network = IoPolicy::network();
    CHECK(network.blockBytes >= 256 * 1024);
    constexpr double kHeaviestBytesPerSecond = 192000.0 * 2 * 4;   // PCM flottant 192 kHz stéréo
    CHECK(static_cast<double>(network.prefetchBytes) >= 10 * kHeaviestBytesPerSecond * 0.9);
    const IoPolicy local = IoPolicy::local();
    CHECK(local.prefetchBytes < network.prefetchBytes);
}

} // namespace

int main() {
    testSequential();
    testReadAhead();
    testSeek();
    testRandomSeeks();
    testStallAndRecovery();
    testCancel();
    testAbandon();
    testOpenTimeout();
    testErrors();
    testRealFile();
    testNetworkPolicy();
    return TEST_RESULT();
}
