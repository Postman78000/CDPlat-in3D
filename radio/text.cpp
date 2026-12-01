#include "text.h"

#include <cstdint>

namespace webradio {

std::string trim(const std::string& text) {
    const char* const spaces = " \t\r\n";
    const size_t first = text.find_first_not_of(spaces);
    if (first == std::string::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(spaces) - first + 1);
}

namespace {

// Lit un point de code à la position `i` et avance. false : séquence invalide
bool nextCodePoint(const std::string& s, size_t& i, uint32_t& cp) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    int extra = 0;
    uint32_t minimum = 0;
    if (c < 0x80) {
        cp = c;
    } else if ((c & 0xE0) == 0xC0) {
        cp = c & 0x1F;
        extra = 1;
        minimum = 0x80;
    } else if ((c & 0xF0) == 0xE0) {
        cp = c & 0x0F;
        extra = 2;
        minimum = 0x800;
    } else if ((c & 0xF8) == 0xF0) {
        cp = c & 0x07;
        extra = 3;
        minimum = 0x10000;
    } else {
        return false;
    }
    if (i + extra >= s.size()) {
        return false;
    }
    for (int k = 1; k <= extra; ++k) {
        const unsigned char next = static_cast<unsigned char>(s[i + k]);
        if ((next & 0xC0) != 0x80) {
            return false;
        }
        cp = (cp << 6) | (next & 0x3F);
    }
    i += static_cast<size_t>(extra) + 1;
    return cp >= minimum && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF);
}

void append(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

} // namespace

bool isValidUtf8(const std::string& text) {
    size_t i = 0;
    uint32_t cp = 0;
    while (i < text.size()) {
        if (!nextCodePoint(text, i, cp)) {
            return false;
        }
    }
    return true;
}

std::string latin1ToUtf8(const std::string& text) {
    std::string out;
    for (const char c : text) {
        append(out, static_cast<unsigned char>(c));
    }
    return out;
}

std::string toUtf8(const std::string& text) {
    return isValidUtf8(text) ? text : latin1ToUtf8(text);
}

std::string foldForSort(const std::string& utf8) {
    std::string out;
    size_t i = 0;
    while (i < utf8.size()) {
        uint32_t cp = 0;
        const size_t before = i;
        if (!nextCodePoint(utf8, i, cp)) {
            out += utf8[before];
            i = before + 1;
            continue;
        }
        if (cp >= 'A' && cp <= 'Z') {
            cp += 'a' - 'A';
        }
        // Latin-1 : U+00C0 à U+00FF, puis quelques lettres étendues
        if (cp >= 0xC0 && cp <= 0xFF && cp != 0xD7 && cp != 0xF7) {
            static const char* const kBase =
                "aaaaaaaceeeeiiiidnooooo*ouuuuyts"
                "aaaaaaaceeeeiiiidnooooo*ouuuuyty";
            cp = static_cast<unsigned char>(kBase[cp - 0xC0]);
        } else if (cp == 0x152 || cp == 0x153) {
            out += "oe";
            continue;
        } else if (cp == 0x2019) {
            cp = '\'';
        } else if (cp >= 0x100 && cp <= 0x17F) {
            struct Range {
                uint32_t last;
                char base;
            };
            static const Range kRanges[] = {
                {0x105, 'a'}, {0x10D, 'c'}, {0x111, 'd'}, {0x11B, 'e'}, {0x123, 'g'},
                {0x127, 'h'}, {0x133, 'i'}, {0x135, 'j'}, {0x138, 'k'}, {0x142, 'l'},
                {0x14B, 'n'}, {0x153, 'o'}, {0x159, 'r'}, {0x161, 's'}, {0x167, 't'},
                {0x173, 'u'}, {0x175, 'w'}, {0x178, 'y'}, {0x17F, 'z'}};
            for (const Range& range : kRanges) {
                if (cp <= range.last) {
                    cp = static_cast<unsigned char>(range.base);
                    break;
                }
            }
        }
        append(out, cp);
    }
    return out;
}

std::string icyStreamTitle(const std::string& packet) {
    const std::string key = "StreamTitle='";
    const size_t start = packet.find(key);
    if (start == std::string::npos) {
        return {};
    }
    const size_t from = start + key.size();
    // Le titre peut contenir des apostrophes : il finit à « '; »
    size_t end = packet.find("';", from);
    if (end == std::string::npos) {
        end = packet.rfind('\'');
        if (end == std::string::npos || end < from) {
            end = packet.size();
        }
    }
    return trim(toUtf8(packet.substr(from, end - from)));
}

std::string formatTitle(const std::string& streamTitle) {
    const std::string clean = trim(streamTitle);
    const size_t dash = clean.find(" - ");
    if (dash == std::string::npos) {
        return clean == "-" ? std::string() : clean;
    }
    const std::string artist = trim(clean.substr(0, dash));
    const std::string title = trim(clean.substr(dash + 3));
    if (artist.empty()) {
        return title;
    }
    if (title.empty()) {
        return artist;
    }
    return artist + " \xE2\x80\x93 " + title;   // tiret demi-cadratin
}

} // namespace webradio
