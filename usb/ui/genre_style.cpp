#include "genre_style.h"

#include "core/equalizer.h"

#include <cctype>
#include <cstring>

namespace cdpusb {

namespace {

// Minuscules sans accents, mots séparés par une seule espace, entourés d'espaces
std::string words(const std::string& text) {
    std::string out = " ";
    for (size_t i = 0; i < text.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size()) {   // Latin-1 accentué en UTF-8
            const unsigned char next = static_cast<unsigned char>(text[++i]) | 0x20;
            c = next >= 0xA0 && next <= 0xA5   ? 'a'
                : next == 0xA7                 ? 'c'
                : next >= 0xA8 && next <= 0xAB ? 'e'
                : next >= 0xAC && next <= 0xAF ? 'i'
                : next >= 0xB2 && next <= 0xB6 ? 'o'
                : next >= 0xB9 && next <= 0xBC ? 'u'
                                               : ' ';
        }
        if (c < 0x80 && std::isalnum(c)) {
            out += static_cast<char>(std::tolower(c));
        } else if (out.back() != ' ') {
            out += ' ';
        }
    }
    if (out.back() != ' ') {
        out += ' ';
    }
    return out;
}

// Dans l'ordre de priorité : « classic rock » est du rock, « latin jazz » du jazz. Une espace
// au début d'un motif impose un début de mot
struct Rule {
    const char* style;
    const char* pattern;
};

constexpr Rule kRules[] = {
    {"metal", "metal"},      {"metal", "thrash"},      {"metal", "grindcore"},
    {"metal", "deathcore"},  {"metal", "hardcore"},
    {"hiphop", "hip hop"},   {"hiphop", "hiphop"},     {"hiphop", " rap "},
    {"hiphop", " trap "},    {"hiphop", " rnb "},      {"hiphop", " r b "},
    {"hiphop", "reggae"},    {"hiphop", " dub "},      {"hiphop", " urban"},
    {"rock", "rock"},        {"rock", "punk"},         {"rock", "grunge"},
    {"electro", "electro"},  {"electro", "techno"},    {"electro", "trance"},
    {"electro", "dubstep"},  {"electro", "synth"},     {"electro", " edm "},
    {"electro", "drum and bass"}, {"electro", "drum n bass"}, {"electro", "downtempo"},
    {"jazz", "jazz"},        {"jazz", "bossa"},        {"jazz", "bebop"},
    {"jazz", "swing"},       {"jazz", "lounge"},
    {"danse", "dance"},      {"danse", "danse"},       {"danse", "disco"},
    {"danse", "house"},      {"danse", " club "},      {"danse", "salsa"},
    {"danse", "zouk"},       {"danse", "latin"},       {"danse", "afro"},
    {"blues", "blues"},      {"blues", " soul"},       {"blues", "funk"},
    {"blues", "gospel"},
    {"country", "country"},  {"country", "folk"},      {"country", "bluegrass"},
    {"country", "americana"}, {"country", "acoust"},   {"country", "celt"},
    {"country", " world "},  {"country", " trad"},
    {"classique", "classi"}, {"classique", "baroque"}, {"classique", "opera"},
    {"classique", "symphon"}, {"classique", "orchestr"}, {"classique", "soundtrack"},
    {"classique", "bande originale"}, {"classique", " ost "}, {"classique", " score "},
    {"classique", "ambient"}, {"classique", "new age"}, {"classique", "instrumental"},
    {"pop", "pop"},          {"pop", "chanson"},       {"pop", "variet"},
    {"pop", " vocal"},
    {"rock", " indie "},     {"rock", "alternati"},
};

} // namespace

int eqStyleForGenre(const std::string& genre) {
    const std::string text = words(genre);
    for (const Rule& rule : kRules) {
        if (text.find(rule.pattern) != std::string::npos) {
            for (int style = 0; style < cdp::kEqStyleCount; ++style) {
                if (std::strcmp(cdp::eqStyleId(style), rule.style) == 0) {
                    return style;
                }
            }
        }
    }
    return -1;
}

} // namespace cdpusb
