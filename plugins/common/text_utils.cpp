#include "text_utils.h"

#include <vector>

#include <cstdint>
#include <cstdio>

namespace cdpui {

namespace {

// Lettres latines U+00C0..U+00FF
const char* const kLatin1[64] = {
    "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
    "D", "N", "O", "O", "O", "O", "O",  "x", "O", "U", "U", "U", "U", "Y", "TH", "ss",
    "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
    "d", "n", "o", "o", "o", "o", "o",  "/", "o", "u", "u", "u", "u", "y", "th", "y"};

const char* transliterate(uint32_t code) {
    if (code >= 0xC0 && code <= 0xFF) {
        return kLatin1[code - 0xC0];
    }
    switch (code) {
        case 0x00A0: return " ";
        case 0x00AB: case 0x00BB: return "\"";
        case 0x0152: return "OE";
        case 0x0153: return "oe";
        case 0x0160: return "S";
        case 0x0161: return "s";
        case 0x0178: return "Y";
        case 0x017D: return "Z";
        case 0x017E: return "z";
        case 0x0141: return "L";
        case 0x0142: return "l";
        case 0x0107: case 0x010D: return "c";
        case 0x0106: case 0x010C: return "C";
        case 0x2018: case 0x2019: case 0x201A: case 0x2032: return "'";
        case 0x201C: case 0x201D: case 0x201E: return "\"";
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: return "-";
        case 0x2026: return "...";
        default: return " ";
    }
}

} // namespace

std::string formatDuration(int seconds) {
    if (seconds < 0) {
        seconds = 0;
    }
    char buffer[32];
    if (seconds >= 3600) {
        std::snprintf(buffer, sizeof(buffer), "%d:%02d:%02d", seconds / 3600,
                      (seconds % 3600) / 60, seconds % 60);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%d:%02d", seconds / 60, seconds % 60);
    }
    return buffer;
}

std::string toLcdAscii(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size());
    size_t i = 0;
    while (i < utf8.size()) {
        const unsigned char lead = static_cast<unsigned char>(utf8[i]);
        if (lead < 0x80) {
            out.push_back((lead >= 0x20 && lead <= 0x7E) ? static_cast<char>(lead) : ' ');
            ++i;
            continue;
        }
        int extra = 0;
        uint32_t code = 0;
        if ((lead & 0xE0) == 0xC0) {
            extra = 1;
            code = lead & 0x1Fu;
        } else if ((lead & 0xF0) == 0xE0) {
            extra = 2;
            code = lead & 0x0Fu;
        } else if ((lead & 0xF8) == 0xF0) {
            extra = 3;
            code = lead & 0x07u;
        } else {
            out.push_back(' ');
            ++i;
            continue;
        }
        ++i;
        for (int k = 0; k < extra && i < utf8.size() &&
                        (static_cast<unsigned char>(utf8[i]) & 0xC0) == 0x80;
             ++k, ++i) {
            code = (code << 6) | (static_cast<unsigned char>(utf8[i]) & 0x3Fu);
        }
        // Les accents combinants sont ignorés (forme décomposée)
        if (code >= 0x0300 && code <= 0x036F) {
            continue;
        }
        out += transliterate(code);
    }
    return out;
}

std::string ellipsizeToWidth(const std::string& text, float maxWidth,
                             const std::function<float(const std::string&)>& width) {
    if (width(text) <= maxWidth) {
        return text;
    }
    const std::string dots = "\xE2\x80\xA6";   // ellipse U+2026
    // Début de chaque caractère UTF-8 : on ne coupe jamais au milieu d'un caractère
    std::vector<size_t> starts;
    for (size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
            starts.push_back(i);
        }
    }
    const auto prefix = [&](size_t characters) {
        return text.substr(0, characters < starts.size() ? starts[characters] : text.size());
    };
    size_t low = 0;
    size_t high = starts.size();
    while (low < high) {
        const size_t mid = (low + high + 1) / 2;
        if (width(prefix(mid) + dots) <= maxWidth) {
            low = mid;
        } else {
            high = mid - 1;
        }
    }
    std::string head = prefix(low);
    while (!head.empty() && head.back() == ' ') {
        head.pop_back();
    }
    return head + dots;
}

} // namespace cdpui
