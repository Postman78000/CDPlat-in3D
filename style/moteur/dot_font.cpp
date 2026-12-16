#include "dot_font.h"

#include <map>

namespace cdpstyle {
namespace {

// Rangées de la lettre puis des jambages ; une rangée est un motif de 5 bits
const std::map<char32_t, std::array<uint8_t, 9>> kGlyphs{
    {U' ', {}},
    {U'!', {4, 4, 4, 4, 4, 0, 4, 0, 0}},
    {U'"', {10, 10, 10, 0, 0, 0, 0, 0, 0}},
    {U'#', {10, 10, 31, 10, 31, 10, 10, 0, 0}},
    {U'$', {4, 15, 20, 14, 5, 30, 4, 0, 0}},
    {U'%', {24, 25, 2, 4, 8, 19, 3, 0, 0}},
    {U'&', {12, 18, 20, 8, 21, 18, 13, 0, 0}},
    {U'\'', {4, 4, 8, 0, 0, 0, 0, 0, 0}},
    {U'(', {2, 4, 8, 8, 8, 4, 2, 0, 0}},
    {U')', {8, 4, 2, 2, 2, 4, 8, 0, 0}},
    {U'*', {0, 4, 21, 14, 21, 4, 0, 0, 0}},
    {U'+', {0, 4, 4, 31, 4, 4, 0, 0, 0}},
    {U',', {0, 0, 0, 0, 0, 12, 4, 8, 0}},
    {U'-', {0, 0, 0, 31, 0, 0, 0, 0, 0}},
    {U'.', {0, 0, 0, 0, 0, 12, 12, 0, 0}},
    {U'/', {0, 1, 2, 4, 8, 16, 0, 0, 0}},
    {U'0', {14, 17, 19, 21, 25, 17, 14, 0, 0}},
    {U'1', {4, 12, 4, 4, 4, 4, 14, 0, 0}},
    {U'2', {14, 17, 1, 2, 4, 8, 31, 0, 0}},
    {U'3', {31, 2, 4, 2, 1, 17, 14, 0, 0}},
    {U'4', {2, 6, 10, 18, 31, 2, 2, 0, 0}},
    {U'5', {31, 16, 30, 1, 1, 17, 14, 0, 0}},
    {U'6', {6, 8, 16, 30, 17, 17, 14, 0, 0}},
    {U'7', {31, 1, 2, 4, 8, 8, 8, 0, 0}},
    {U'8', {14, 17, 17, 14, 17, 17, 14, 0, 0}},
    {U'9', {14, 17, 17, 15, 1, 2, 12, 0, 0}},
    {U':', {0, 12, 12, 0, 12, 12, 0, 0, 0}},
    {U';', {0, 12, 12, 0, 12, 4, 8, 0, 0}},
    {U'<', {2, 4, 8, 16, 8, 4, 2, 0, 0}},
    {U'=', {0, 0, 31, 0, 31, 0, 0, 0, 0}},
    {U'>', {8, 4, 2, 1, 2, 4, 8, 0, 0}},
    {U'?', {14, 17, 1, 2, 4, 0, 4, 0, 0}},
    {U'@', {14, 17, 1, 13, 21, 21, 14, 0, 0}},
    {U'A', {14, 17, 17, 17, 31, 17, 17, 0, 0}},
    {U'B', {30, 17, 17, 30, 17, 17, 30, 0, 0}},
    {U'C', {14, 17, 16, 16, 16, 17, 14, 0, 0}},
    {U'D', {28, 18, 17, 17, 17, 18, 28, 0, 0}},
    {U'E', {31, 16, 16, 30, 16, 16, 31, 0, 0}},
    {U'F', {31, 16, 16, 30, 16, 16, 16, 0, 0}},
    {U'G', {14, 17, 16, 23, 17, 17, 15, 0, 0}},
    {U'H', {17, 17, 17, 31, 17, 17, 17, 0, 0}},
    {U'I', {14, 4, 4, 4, 4, 4, 14, 0, 0}},
    {U'J', {7, 2, 2, 2, 2, 18, 12, 0, 0}},
    {U'K', {17, 18, 20, 24, 20, 18, 17, 0, 0}},
    {U'L', {16, 16, 16, 16, 16, 16, 31, 0, 0}},
    {U'M', {17, 27, 21, 21, 17, 17, 17, 0, 0}},
    {U'N', {17, 17, 25, 21, 19, 17, 17, 0, 0}},
    {U'O', {14, 17, 17, 17, 17, 17, 14, 0, 0}},
    {U'P', {30, 17, 17, 30, 16, 16, 16, 0, 0}},
    {U'Q', {14, 17, 17, 17, 21, 18, 13, 0, 0}},
    {U'R', {30, 17, 17, 30, 20, 18, 17, 0, 0}},
    {U'S', {15, 16, 16, 14, 1, 1, 30, 0, 0}},
    {U'T', {31, 4, 4, 4, 4, 4, 4, 0, 0}},
    {U'U', {17, 17, 17, 17, 17, 17, 14, 0, 0}},
    {U'V', {17, 17, 17, 17, 17, 10, 4, 0, 0}},
    {U'W', {17, 17, 17, 21, 21, 21, 10, 0, 0}},
    {U'X', {17, 17, 10, 4, 10, 17, 17, 0, 0}},
    {U'Y', {17, 17, 17, 10, 4, 4, 4, 0, 0}},
    {U'Z', {31, 1, 2, 4, 8, 16, 31, 0, 0}},
    {U'[', {14, 8, 8, 8, 8, 8, 14, 0, 0}},
    {U']', {14, 2, 2, 2, 2, 2, 14, 0, 0}},
    {U'_', {0, 0, 0, 0, 0, 0, 31, 0, 0}},
    {U'a', {0, 0, 14, 1, 15, 17, 15, 0, 0}},
    {U'b', {16, 16, 22, 25, 17, 17, 30, 0, 0}},
    {U'c', {0, 0, 14, 16, 16, 17, 14, 0, 0}},
    {U'd', {1, 1, 13, 19, 17, 17, 15, 0, 0}},
    {U'e', {0, 0, 14, 17, 31, 16, 14, 0, 0}},
    {U'f', {6, 9, 8, 28, 8, 8, 8, 0, 0}},
    {U'g', {0, 0, 15, 17, 17, 17, 15, 1, 14}},
    {U'h', {16, 16, 22, 25, 17, 17, 17, 0, 0}},
    {U'i', {4, 0, 12, 4, 4, 4, 14, 0, 0}},
    {U'j', {2, 0, 6, 2, 2, 2, 2, 18, 12}},
    {U'k', {16, 16, 18, 20, 24, 20, 18, 0, 0}},
    {U'l', {12, 4, 4, 4, 4, 4, 14, 0, 0}},
    {U'm', {0, 0, 26, 21, 21, 21, 21, 0, 0}},
    {U'n', {0, 0, 22, 25, 17, 17, 17, 0, 0}},
    {U'o', {0, 0, 14, 17, 17, 17, 14, 0, 0}},
    {U'p', {0, 0, 30, 17, 17, 17, 30, 16, 16}},
    {U'q', {0, 0, 15, 17, 17, 17, 15, 1, 1}},
    {U'r', {0, 0, 22, 25, 16, 16, 16, 0, 0}},
    {U's', {0, 0, 15, 16, 14, 1, 30, 0, 0}},
    {U't', {8, 8, 28, 8, 8, 9, 6, 0, 0}},
    {U'u', {0, 0, 17, 17, 17, 19, 13, 0, 0}},
    {U'v', {0, 0, 17, 17, 17, 10, 4, 0, 0}},
    {U'w', {0, 0, 17, 17, 21, 21, 10, 0, 0}},
    {U'x', {0, 0, 17, 10, 4, 10, 17, 0, 0}},
    {U'y', {0, 0, 17, 17, 17, 17, 15, 1, 14}},
    {U'z', {0, 0, 31, 2, 4, 8, 31, 0, 0}},
    {U'·', {0, 0, 0, 4}},
    {U'ı', {0, 0, 12, 4, 4, 4, 14}},                // « i » sans point, sous un accent
};

enum class Mark { None, Acute, Grave, Circumflex, Diaeresis, Tilde, Cedilla };

struct Accented {
    char32_t letter;
    Mark mark;
};

const std::map<char32_t, Accented> kAccented = [] {
    std::map<char32_t, Accented> all;
    const auto add = [&](const char32_t* letters, const char32_t* bases, Mark mark) {
        for (int i = 0; letters[i]; ++i) {
            all[letters[i]] = {bases[i], mark};
        }
    };
    add(U"áéíóúýÁÉÍÓÚÝ", U"aeıouyAEIOUY", Mark::Acute);
    add(U"àèìòùÀÈÌÒÙ", U"aeıouAEIOU", Mark::Grave);
    add(U"âêîôûÂÊÎÔÛ", U"aeıouAEIOU", Mark::Circumflex);
    add(U"äëïöüÿÄËÏÖÜ", U"aeıouyAEIOU", Mark::Diaeresis);
    add(U"ãñõÃÑÕ", U"anoANO", Mark::Tilde);
    add(U"çÇ", U"cC", Mark::Cedilla);
    return all;
}();

// Ponctuation typographique et ligatures : ce que la police sait écrire à leur place
const std::map<char32_t, const char32_t*> kReplaced{
    {U'’', U"'"},  {U'‘', U"'"},  {U'“', U"\""}, {U'”', U"\""}, {U'«', U"\""}, {U'»', U"\""},
    {U'–', U"-"},  {U'—', U"-"},  {U'…', U"..."}, {U'œ', U"oe"},  {U'Œ', U"OE"},  {U'æ', U"ae"},
    {U'Æ', U"AE"}, {U'ß', U"ss"}, {U'\u00a0', U" "}, {U'\u202f', U" "},
};

char32_t next(const std::string& s, size_t& i) {
    const auto first = static_cast<unsigned char>(s[i++]);
    const int more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
    char32_t value = more ? first & (0x3F >> more) : first;
    for (int k = 0; k < more && i < s.size(); ++k) {
        value = (value << 6) | (static_cast<unsigned char>(s[i++]) & 0x3F);
    }
    return value;
}

bool add(char32_t letter, std::vector<DotGlyph>& out) {
    Mark mark = Mark::None;
    const auto accented = kAccented.find(letter);
    if (accented != kAccented.end()) {
        letter = accented->second.letter;
        mark = accented->second.mark;
    }
    const auto found = kGlyphs.find(letter);
    if (found == kGlyphs.end()) {
        return false;
    }
    DotGlyph glyph{};
    for (size_t row = 0; row < found->second.size(); ++row) {
        glyph[row + kDotBody] = found->second[row];
    }
    if (mark == Mark::Cedilla) {
        glyph[kDotBody + 7] = 4;
        glyph[kDotBody + 8] = 8;
    } else if (mark != Mark::None) {
        static const uint8_t shapes[][2] = {{2, 4}, {8, 4}, {4, 10}, {0, 10}, {13, 22}};
        const auto* shape = shapes[static_cast<int>(mark) - 1];
        // Au-dessus d'une minuscule, l'accent descend jusqu'à elle
        const bool low = letter >= U'a' && letter != U'b' && letter != U'd';
        const int top = low ? kDotBody : 0;
        glyph[top] = shape[0];
        glyph[top + 1] = shape[1];
    }
    out.push_back(glyph);
    return true;
}

} // namespace

bool dotText(const std::string& utf8, std::vector<DotGlyph>& out) {
    out.clear();
    for (size_t i = 0; i < utf8.size();) {
        const char32_t letter = next(utf8, i);
        const auto replaced = kReplaced.find(letter);
        if (replaced != kReplaced.end()) {
            for (const char32_t* c = replaced->second; *c; ++c) {
                if (!add(*c, out)) {
                    return false;
                }
            }
        } else if (!add(letter, out)) {
            return false;
        }
    }
    return true;
}

} // namespace cdpstyle
