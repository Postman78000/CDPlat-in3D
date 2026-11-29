#include "../plugins/player_champagne_web/text_utils.h"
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
    return TEST_RESULT();
}
