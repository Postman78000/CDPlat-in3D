// Outils de texte de la bibliothèque : réparation des étiquettes, clés de tri et de
// comparaison, ordre naturel. Exigences couvertes : EF-ID-01, EF-ID-08, ENF-08, ENF-16

#include "test_check.h"
#include "usb/library/text.h"

#include <cstdio>
#include <string>

using namespace cdpusb;

namespace {

void expectText(const std::string& actual, const std::string& expected, int line) {
    if (actual != expected) {
        std::fprintf(stderr, "tests/test_usb_text.cpp:%d: ECHEC : « %s » au lieu de « %s »\n", line,
                     actual.c_str(), expected.c_str());
        ++g_testFailures;
    }
}
#define EXPECT_TEXT(actual, expected) expectText((actual), (expected), __LINE__)

void testUtf8() {
    CHECK(isValidUtf8(""));
    CHECK(isValidUtf8("abc"));
    CHECK(isValidUtf8("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x8E\xB5"));
    CHECK(!isValidUtf8("caf\xE9"));
    CHECK(!isValidUtf8("\xC3"));                    // séquence tronquée
    CHECK(!isValidUtf8("\xC0\x80"));                // forme trop longue
    CHECK(!isValidUtf8("\xED\xA0\x80"));            // demi-substitut
    CHECK(!isValidUtf8("\xF4\x90\x80\x80"));        // au-delà de U+10FFFF
    CHECK(isValidUtf8("\xEF\xBF\xBD"));             // U+FFFD légitime

    EXPECT_TEXT(latin1ToUtf8("caf\xE9"), "caf\xC3\xA9");
}

void testRepair() {
    // « Café » en UTF-8 lu comme du Latin-1 : « CafÃ© »
    EXPECT_TEXT(repairLatin1Mojibake("Caf\xC3\x83\xC2\xA9"), "Caf\xC3\xA9");
    // Texte correct : inchangé
    EXPECT_TEXT(repairLatin1Mojibake("Caf\xC3\xA9"), "Caf\xC3\xA9");
    EXPECT_TEXT(repairLatin1Mojibake("Cafe"), "Cafe");
    // Un vrai « Ã » suivi de lettres ne forme pas d'UTF-8 : inchangé
    EXPECT_TEXT(repairLatin1Mojibake("\xC3\x83" "bc"), "\xC3\x83" "bc");
    // Hors Latin-1 : inchangé
    EXPECT_TEXT(repairLatin1Mojibake("\xE2\x82\xAC"), "\xE2\x82\xAC");
    EXPECT_TEXT(repairLatin1Mojibake(""), "");
}

void testLimit() {
    EXPECT_TEXT(limitText("abc"), "abc");
    EXPECT_TEXT(limitText("a\tb\nc"), "a b c");
    EXPECT_TEXT(limitText("caf\xE9"), "caf?");
    const std::string big(10000, 'x');
    CHECK(limitText(big).size() == kMaxTextBytes);
    // Pas de caractère coupé en deux : « é » (2 octets) en limite de longueur
    std::string accents;
    for (int i = 0; i < 400; ++i) {
        accents += "\xC3\xA9";
    }
    const std::string cut = limitText(accents, 101);
    CHECK(cut.size() == 100);
    CHECK(isValidUtf8(cut));
    EXPECT_TEXT(limitText("  x  "), "  x  ");
    EXPECT_TEXT(trim("  x \t"), "x");
    EXPECT_TEXT(trim("   "), "");
}

void testFold() {
    EXPECT_TEXT(foldKey("Édith Piaf"), "edith piaf");
    EXPECT_TEXT(foldKey("ÀÉÎÕÜ àéîõü"), "aeiou aeiou");
    EXPECT_TEXT(foldKey("Æon œuvre ß Ørsted Łódź"), "aeon oeuvre ss orsted lodz");
    EXPECT_TEXT(foldKey("Ĳ Ğ ş ž"), "ij g s z");
    EXPECT_TEXT(foldKey("Beyoncé’s"), "beyonce's");
    EXPECT_TEXT(foldKey("A\xE2\x80\x93" "B"), "a-b");
    // Décomposé (e + accent combinant)
    EXPECT_TEXT(foldKey("e\xCC\x81" "cole"), "ecole");
    // Grec et cyrillique en minuscules, sans suppression d'accents
    EXPECT_TEXT(foldKey("\xCE\x91\xCE\x92"), "\xCE\xB1\xCE\xB2");
    EXPECT_TEXT(foldKey("\xD0\x9F\xD1\x80\xD0\xB8"), "\xD0\xBF\xD1\x80\xD0\xB8");
    // Japonais : par point de code, inchangé
    EXPECT_TEXT(foldKey("\xE6\x97\xA5\xE6\x9C\xAC"), "\xE6\x97\xA5\xE6\x9C\xAC");
    // Octet invalide : conservé
    EXPECT_TEXT(foldKey("caf\xE9"), "cafe");   // lu comme du Latin-1
}

void testSortKey() {
    EXPECT_TEXT(sortKey("The Beatles"), "beatles");
    EXPECT_TEXT(sortKey("THE BEATLES"), "beatles");
    EXPECT_TEXT(sortKey("Le Tigre"), "tigre");
    EXPECT_TEXT(sortKey("La Femme"), "femme");
    EXPECT_TEXT(sortKey("Les Négresses Vertes"), "negresses vertes");
    EXPECT_TEXT(sortKey("L'Impératrice"), "imperatrice");
    EXPECT_TEXT(sortKey("L\xE2\x80\x99" "Aigle"), "aigle");
    // Un nom qui n'est que l'article reste entier
    EXPECT_TEXT(sortKey("The"), "the");
    EXPECT_TEXT(sortKey("Theory of a Deadman"), "theory of a deadman");
    EXPECT_TEXT(sortKey("Lemon Jelly"), "lemon jelly");
    EXPECT_TEXT(sortKey("  Les Wampas"), "wampas");
}

void testNatural() {
    CHECK(naturalCompare("a2", "a10") < 0);
    CHECK(naturalCompare("a10", "a2") > 0);
    CHECK(naturalCompare("a2", "a2") == 0);
    CHECK(naturalCompare("a02", "a2") > 0);   // à valeur égale, le plus court d'abord
    CHECK(naturalCompare("piste 9", "piste 10") < 0);
    CHECK(naturalCompare("abc", "abd") < 0);
    CHECK(naturalCompare("abc", "abcd") < 0);
    CHECK(naturalCompare("", "a") < 0);
    CHECK(naturalCompare("1-2", "1-10") < 0);
    CHECK(naturalCompare("x99999999999999999999", "x100000000000000000000") < 0);
}

} // namespace

int main() {
    testUtf8();
    testRepair();
    testLimit();
    testFold();
    testSortKey();
    testNatural();
    return TEST_RESULT();
}
