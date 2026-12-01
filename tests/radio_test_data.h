#pragma once

// Trames audio de silence construites octet par octet : aucun fichier ni encodeur

#include <cstdint>
#include <string>
#include <vector>

// MPEG-1 couche III, 128 kbit/s, 44,1 kHz, stéréo : informations annexes nulles,
// soit 1152 échantillons de silence en 417 octets
inline std::string silentMp3Frame() {
    std::string frame(417, '\0');
    frame[0] = static_cast<char>(0xFF);
    frame[1] = static_cast<char>(0xFB);
    frame[2] = static_cast<char>(0x90);
    return frame;
}

// AAC-LC 44,1 kHz stéréo : trame brute de silence et sa configuration
inline std::vector<uint8_t> silentAacRaw() { return {0x21, 0x10, 0x04, 0x60, 0x8C, 0x1C}; }
inline std::vector<uint8_t> silentAacConfig() { return {0x12, 0x10}; }
