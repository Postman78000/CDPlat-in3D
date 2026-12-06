#include "../plugins/common/text_utils.h"
#include "test_check.h"

using namespace cdpui;

int main() {
    CHECK(formatDuration(-5) == "0:00");
    CHECK(formatDuration(59) == "0:59");
    CHECK(formatDuration(3599) == "59:59");
    CHECK(formatDuration(3600) == "1:00:00");

    CHECK(toLcdAscii("\xC3\x89l\xC3\xA9phant") == "Elephant");          // Éléphant
    CHECK(toLcdAscii("E\xCC\x81t\xC3\xA9") == "Ete");                   // accent combinant
    CHECK(toLcdAscii("C\xC5\x93ur \xE2\x80\x99\xE2\x80\xA6") == "Coeur '...");
    CHECK(toLcdAscii("a\tb\n") == "a b ");
    CHECK(toLcdAscii("\xE6\x97\xA5") == " ");                           // non latin
    CHECK(toLcdAscii("\xC3") == " " || toLcdAscii("\xC3").size() <= 1);  // UTF-8 tronqué
    CHECK(toLcdAscii("\xFF\x41") == " A");

    // Troncature par « … » à largeur mesurée (B4) : 10 px par caractère, « … » compris
    const auto width = [](const std::string& s) {
        float w = 0;
        for (const unsigned char c : s) {
            w += (c & 0xC0) == 0x80 ? 0.0f : 10.0f;
        }
        return w;
    };
    CHECK(ellipsizeToWidth("Court", 100, width) == "Court");
    CHECK(ellipsizeToWidth("Exactement dix", 140, width) == "Exactement dix");
    const std::string cut = ellipsizeToWidth("Un titre beaucoup trop long", 100, width);
    const std::string dots = "\xE2\x80\xA6";
    const std::string eacute = "\xC3\xA9";
    CHECK(cut == "Un titre " + dots || cut == "Un titre" + dots);
    CHECK(width(cut) <= 100);
    CHECK(cut.size() >= 3 && cut.substr(cut.size() - 3) == dots);   // l'ellipse reste visible
    // Caractères multi-octets : jamais coupés en deux
    const std::string word = "" + std::string("\xC3\xA9""t") + eacute;
    const std::string accents = ellipsizeToWidth(word + " " + word + " " + word, 60, width);
    CHECK(width(accents) <= 60 && accents == word + " " + eacute + dots);
    CHECK(ellipsizeToWidth("abcdef", 10, width) == dots);           // plus étroit que deux caractères
    return TEST_RESULT();
}
