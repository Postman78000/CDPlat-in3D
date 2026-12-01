#include "aac_decoder.h"

namespace webradio {

namespace {

constexpr int kRates[] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                          22050, 16000, 12000, 11025, 8000,  7350};
constexpr int kRateCount = static_cast<int>(sizeof(kRates) / sizeof(kRates[0]));

class BitReader {
public:
    explicit BitReader(const std::vector<uint8_t>& data) : data_(data) {}
    unsigned read(int bits) {
        unsigned value = 0;
        for (int i = 0; i < bits; ++i) {
            const size_t byte = position_ / 8;
            const unsigned bit = byte < data_.size()
                                     ? (data_[byte] >> (7 - position_ % 8)) & 1u
                                     : 0u;
            value = (value << 1) | bit;
            ++position_;
        }
        return value;
    }

private:
    const std::vector<uint8_t>& data_;
    size_t position_{0};
};

} // namespace

bool adtsFromRaw(const std::vector<uint8_t>& asc, const uint8_t* data, size_t size,
                 std::vector<uint8_t>& out) {
    if (asc.size() < 2) {
        return false;
    }
    BitReader bits(asc);
    unsigned object = bits.read(5);
    const unsigned rate = bits.read(4);
    const unsigned channels = bits.read(4);
    // Signalisation explicite SBR ou PS : le profil de base suit la fréquence
    // d'extension ; l'ADTS ne transmet que lui, le décodeur retrouve le reste
    if (object == 5 || object == 29) {
        if (bits.read(4) == 15) {
            bits.read(24);
        }
        object = bits.read(5);
    }
    const size_t length = size + 7;
    if (object < 1 || object > 4 || rate >= kRateCount || channels < 1 || channels > 7 ||
        length >= (1u << 13)) {
        return false;
    }
    out.resize(length);
    out[0] = 0xFF;
    out[1] = 0xF1;   // MPEG-4, sans CRC
    out[2] = static_cast<uint8_t>(((object - 1) << 6) | (rate << 2) | (channels >> 2));
    out[3] = static_cast<uint8_t>(((channels & 3) << 6) | (length >> 11));
    out[4] = static_cast<uint8_t>((length >> 3) & 0xFF);
    out[5] = static_cast<uint8_t>(((length & 7) << 5) | 0x1F);
    out[6] = 0xFC;
    for (size_t i = 0; i < size; ++i) {
        out[7 + i] = data[i];
    }
    return true;
}

bool parseAdtsHeader(const uint8_t* data, size_t size, int& sampleRate, int& channels) {
    if (size < 7 || data[0] != 0xFF || (data[1] & 0xF6) != 0xF0) {
        return false;
    }
    const int rate = (data[2] >> 2) & 0x0F;
    if (rate >= kRateCount) {
        return false;
    }
    sampleRate = kRates[rate];
    channels = ((data[2] & 1) << 2) | (data[3] >> 6);
    if (channels == 0) {
        channels = 2;
    }
    return true;
}

} // namespace webradio
