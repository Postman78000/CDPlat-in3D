#include "text.h"

#include <cstdint>
#include <cstring>

namespace cdpusb {

namespace {

// Décode un point de code ; en cas d'erreur, rend l'octet en U+FFFD et avance de 1
uint32_t decode(std::string_view text, size_t& at) {
    const auto byte = [&](size_t i) { return static_cast<unsigned char>(text[i]); };
    const unsigned char lead = byte(at);
    int extra = 0;
    uint32_t code = 0;
    uint32_t minimum = 0;
    if (lead < 0x80) {
        ++at;
        return lead;
    } else if ((lead & 0xE0) == 0xC0) {
        extra = 1; code = lead & 0x1F; minimum = 0x80;
    } else if ((lead & 0xF0) == 0xE0) {
        extra = 2; code = lead & 0x0F; minimum = 0x800;
    } else if ((lead & 0xF8) == 0xF0) {
        extra = 3; code = lead & 0x07; minimum = 0x10000;
    } else {
        ++at;
        return 0xFFFD;
    }
    if (at + static_cast<size_t>(extra) >= text.size()) {
        ++at;
        return 0xFFFD;
    }
    for (int i = 1; i <= extra; ++i) {
        const unsigned char next = byte(at + static_cast<size_t>(i));
        if ((next & 0xC0) != 0x80) {
            ++at;
            return 0xFFFD;
        }
        code = (code << 6) | (next & 0x3F);
    }
    if (code < minimum || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) {
        ++at;
        return 0xFFFD;
    }
    at += static_cast<size_t>(extra) + 1;
    return code;
}

void encode(std::string& out, uint32_t code) {
    if (code < 0x80) {
        out.push_back(static_cast<char>(code));
    } else if (code < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (code >> 6)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else if (code < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (code >> 12)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (code >> 18)));
        out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
    }
}

// U+00C0..U+00FF : '1' = « ae », '2' = « th », '3' = « ss », '*' = inchangé
constexpr char kLatin1Upper[] = "AAAAAA1CEEEEIIIIDNOOOOO*OUUUUY23";   // C0..DF
constexpr char kLatin1Lower[] = "aaaaaa1ceeeeiiiidnooooo*ouuuuy2y";   // E0..FF
// U+0100..U+017F : '4' = « ij », '5' = « oe »
constexpr char kLatinA[] =
    "aaaaaa" "cccccccc" "dddd" "eeeeeeeeee" "gggggggg" "hhhh" "iiiiiiiiii" "44" "jj"
    "kkk" "llllllllll" "nnnnnnnnn" "oooooo" "55" "rrrrrr" "ssssssss" "tttttt"
    "uuuuuuuuuuuu" "ww" "yyy" "zzzzzz" "s";
static_assert(sizeof(kLatin1Upper) == 33 && sizeof(kLatin1Lower) == 33, "table Latin-1");
static_assert(sizeof(kLatinA) == 129, "table Latin étendu A");

void appendMapped(std::string& out, char mapped, uint32_t original) {
    switch (mapped) {
    case '1': out += "ae"; break;
    case '2': out += "th"; break;
    case '3': out += "ss"; break;
    case '4': out += "ij"; break;
    case '5': out += "oe"; break;
    case '*': encode(out, original); break;
    default:
        out.push_back(mapped >= 'A' && mapped <= 'Z' ? static_cast<char>(mapped + 32) : mapped);
    }
}

void fold(std::string& out, uint32_t code) {
    if (code < 0x80) {
        out.push_back(code >= 'A' && code <= 'Z' ? static_cast<char>(code + 32)
                                                 : static_cast<char>(code));
    } else if (code >= 0xC0 && code <= 0xDF) {
        appendMapped(out, kLatin1Upper[code - 0xC0], code);
    } else if (code >= 0xE0 && code <= 0xFF) {
        appendMapped(out, kLatin1Lower[code - 0xE0], code);
    } else if (code >= 0x100 && code <= 0x17F) {
        appendMapped(out, kLatinA[code - 0x100], code);
    } else if (code >= 0x300 && code <= 0x36F) {
        // marque combinante : retirée
    } else if (code >= 0x391 && code <= 0x3A9) {
        encode(out, code + 0x20);       // grec majuscule
    } else if (code >= 0x410 && code <= 0x42F) {
        encode(out, code + 0x20);       // cyrillique majuscule
    } else if (code >= 0x400 && code <= 0x40F) {
        encode(out, code + 0x50);
    } else if (code == 0x2018 || code == 0x2019 || code == 0x02BC) {
        out.push_back('\'');            // apostrophes typographiques
    } else if (code == 0x2010 || code == 0x2011 || code == 0x2012 || code == 0x2013 ||
               code == 0x2014) {
        out.push_back('-');
    } else if (code == 0xA0 || code == 0x2009 || code == 0x202F) {
        out.push_back(' ');
    } else {
        encode(out, code);
    }
}

bool startsWith(const std::string& text, const char* prefix) {
    return text.compare(0, std::strlen(prefix), prefix) == 0;
}

} // namespace

bool isValidUtf8(std::string_view text) {
    size_t at = 0;
    while (at < text.size()) {
        const size_t before = at;
        const uint32_t code = decode(text, at);
        if (code == 0xFFFD && at == before + 1) {
            // U+FFFD valide encodé sur 3 octets : avance de 3
            return false;
        }
    }
    return true;
}

std::string latin1ToUtf8(std::string_view text) {
    std::string out;
    out.reserve(text.size() + text.size() / 4);
    for (const char c : text) {
        encode(out, static_cast<unsigned char>(c));
    }
    return out;
}

std::string limitText(std::string_view text, size_t maxBytes) {
    std::string out;
    out.reserve(text.size() < maxBytes ? text.size() : maxBytes);
    size_t at = 0;
    while (at < text.size()) {
        const size_t before = at;
        uint32_t code = decode(text, at);
        if (code == 0xFFFD && at == before + 1) {
            code = '?';                  // octet invalide
        }
        if (code < 0x20 || code == 0x7F) {
            code = ' ';
        }
        std::string piece;
        encode(piece, code);
        if (out.size() + piece.size() > maxBytes) {
            break;
        }
        out += piece;
    }
    return out;
}

std::string repairLatin1Mojibake(const std::string& utf8) {
    // Tous les caractères doivent tenir sur un octet Latin-1, dont un au moins
    // en dehors de l'ASCII ; les octets doivent alors former de l'UTF-8 valide
    std::string bytes;
    bool high = false;
    size_t at = 0;
    while (at < utf8.size()) {
        const uint32_t code = decode(utf8, at);
        if (code > 0xFF) {
            return utf8;
        }
        high = high || code >= 0x80;
        bytes.push_back(static_cast<char>(code));
    }
    if (!high || !isValidUtf8(bytes)) {
        return utf8;
    }
    return bytes;
}

std::string trim(std::string_view text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && (text[begin] == ' ' || text[begin] == '\t')) {
        ++begin;
    }
    while (end > begin && (text[end - 1] == ' ' || text[end - 1] == '\t')) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

std::string foldKey(std::string_view utf8) {
    std::string out;
    out.reserve(utf8.size());
    size_t at = 0;
    while (at < utf8.size()) {
        const size_t before = at;
        uint32_t code = decode(utf8, at);
        if (code == 0xFFFD && at == before + 1) {
            code = static_cast<unsigned char>(utf8[before]);   // octet isolé
        }
        fold(out, code);
    }
    return out;
}

std::string sortKey(std::string_view utf8) {
    std::string key = foldKey(utf8);
    size_t begin = 0;
    while (begin < key.size() && key[begin] == ' ') {
        ++begin;
    }
    key.erase(0, begin);
    static const char* const kArticles[] = {"the ", "les ", "le ", "la ", "l'"};
    for (const char* article : kArticles) {
        const size_t length = std::strlen(article);
        if (startsWith(key, article) && key.size() > length) {
            key.erase(0, length);
            break;
        }
    }
    return key;
}

int naturalCompare(std::string_view a, std::string_view b) {
    size_t i = 0;
    size_t j = 0;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    while (i < a.size() && j < b.size()) {
        if (digit(a[i]) && digit(b[j])) {
            size_t endA = i;
            size_t endB = j;
            while (endA < a.size() && digit(a[endA])) ++endA;
            while (endB < b.size() && digit(b[endB])) ++endB;
            size_t startA = i;
            size_t startB = j;
            while (startA + 1 < endA && a[startA] == '0') ++startA;
            while (startB + 1 < endB && b[startB] == '0') ++startB;
            const size_t lengthA = endA - startA;
            const size_t lengthB = endB - startB;
            if (lengthA != lengthB) {
                return lengthA < lengthB ? -1 : 1;
            }
            const int cmp = a.compare(startA, lengthA, b.substr(startB, lengthB));
            if (cmp != 0) {
                return cmp < 0 ? -1 : 1;
            }
            // Mêmes valeurs : le plus court (moins de zéros) d'abord
            if (endA - i != endB - j) {
                return (endA - i) < (endB - j) ? -1 : 1;
            }
            i = endA;
            j = endB;
        } else {
            if (a[i] != b[j]) {
                return static_cast<unsigned char>(a[i]) < static_cast<unsigned char>(b[j]) ? -1 : 1;
            }
            ++i;
            ++j;
        }
    }
    if (i < a.size()) return 1;
    if (j < b.size()) return -1;
    return 0;
}

} // namespace cdpusb
