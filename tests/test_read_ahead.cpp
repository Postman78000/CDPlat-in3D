#include "../src/SectorReadAhead.hpp"
#include "test_check.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <thread>
#include <vector>

namespace {

// Chaque secteur simulé porte son numéro dans ses quatre premiers octets
void fill(void* buffer, cdp_lsn_t lsn, int count) {
    unsigned char* out = static_cast<unsigned char*>(buffer);
    for (int i = 0; i < count; ++i) {
        const cdp_lsn_t number = lsn + i;
        std::memcpy(out + static_cast<size_t>(i) * kCdSectorBytes, &number, sizeof(number));
    }
}

// Consomme toute la plage ; retourne les numéros reçus
std::vector<cdp_lsn_t> drain(SectorReadAhead& reader, std::chrono::milliseconds pace = {}) {
    const std::atomic<bool> cancel{false};
    std::vector<unsigned char> sector(kCdSectorBytes);
    std::vector<cdp_lsn_t> numbers;
    while (reader.pop(sector.data(), cancel)) {
        cdp_lsn_t number = 0;
        std::memcpy(&number, sector.data(), sizeof(number));
        numbers.push_back(number);
        std::this_thread::sleep_for(pace);
    }
    return numbers;
}

bool isRange(const std::vector<cdp_lsn_t>& numbers, cdp_lsn_t first, cdp_lsn_t last) {
    if (numbers.size() != static_cast<size_t>(last - first + 1)) {
        return false;
    }
    for (size_t i = 0; i < numbers.size(); ++i) {
        if (numbers[i] != first + static_cast<cdp_lsn_t>(i)) {
            return false;
        }
    }
    return true;
}

void testWholeRange() {
    std::atomic<bool> outOfRange{false};
    SectorReadAhead reader(
        [&](void* buffer, cdp_lsn_t lsn, int count) {
            if (lsn < 100 || lsn + count - 1 > 1099 || count > 20) outOfRange = true;
            fill(buffer, lsn, count);
            return count;
        },
        100, 1099);
    CHECK(isRange(drain(reader), 100, 1099));
    CHECK(!reader.failed());
    CHECK(!outOfRange);
}

// Plage plus courte que la réserve initiale, et lectures incomplètes
void testShortRangeAndShortReads() {
    SectorReadAhead reader(
        [](void* buffer, cdp_lsn_t lsn, int count) {
            const int done = count > 3 ? 3 : count;
            fill(buffer, lsn, done);
            return done;
        },
        5, 25);
    CHECK(isRange(drain(reader), 5, 25));
    CHECK(!reader.failed());
}

void testBoundedReadAhead() {
    std::atomic<int> delivered{0};
    SectorReadAhead::Settings settings;
    settings.capacitySectors = 40;
    settings.prebufferSectors = 20;
    SectorReadAhead reader(
        [&](void* buffer, cdp_lsn_t lsn, int count) {
            fill(buffer, lsn, count);
            delivered += count;
            return count;
        },
        0, 9999, settings);
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    CHECK(delivered == 40);
}

// L'avance accumulée couvre une attente du lecteur : le consommateur, cadencé
// à 4 ms par secteur, n'attend jamais le bloc bloqué pendant 100 ms
void testStallIsAbsorbed() {
    SectorReadAhead::Settings settings;
    settings.capacitySectors = 100;
    settings.prebufferSectors = 60;
    SectorReadAhead reader(
        [](void* buffer, cdp_lsn_t lsn, int count) {
            if (lsn == 100) std::this_thread::sleep_for(std::chrono::milliseconds(100));
            fill(buffer, lsn, count);
            return count;
        },
        0, 199, settings);
    const std::atomic<bool> cancel{false};
    std::vector<unsigned char> sector(kCdSectorBytes);
    std::chrono::steady_clock::duration longest{};
    CHECK(reader.pop(sector.data(), cancel));
    for (int i = 1; i < 200; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
        const auto before = std::chrono::steady_clock::now();
        CHECK(reader.pop(sector.data(), cancel));
        const auto waited = std::chrono::steady_clock::now() - before;
        if (waited > longest) longest = waited;
    }
    CHECK(longest < std::chrono::milliseconds(50));
}

// Un bloc refusé est relu secteur par secteur jusqu'au premier illisible
void testReadError() {
    SectorReadAhead reader(
        [](void* buffer, cdp_lsn_t lsn, int count) {
            if (lsn <= 57 && lsn + count > 57) return -1;
            fill(buffer, lsn, count);
            return count;
        },
        0, 199);
    CHECK(isRange(drain(reader), 0, 56));
    CHECK(reader.failed());
    CHECK(reader.failedSector() == 57);
}

void testCancelAndDestroy() {
    const auto started = std::chrono::steady_clock::now();
    {
        std::atomic<bool> cancel{false};
        SectorReadAhead reader(
            [](void* buffer, cdp_lsn_t lsn, int count) {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
                fill(buffer, lsn, count);
                return count;
            },
            0, 100000);
        std::thread canceller([&cancel] {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            cancel = true;
        });
        std::vector<unsigned char> sector(kCdSectorBytes);
        // Réserve initiale non atteinte : pop attend jusqu'à l'annulation
        CHECK(!reader.pop(sector.data(), cancel));
        canceller.join();
    }
    CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(1));
}

}  // namespace

int main() {
    testWholeRange();
    testShortRangeAndShortReads();
    testBoundedReadAhead();
    testStallIsAbsorbed();
    testReadError();
    testCancelAndDestroy();
    return TEST_RESULT();
}
