// Textes des flux : StreamTitle, encodages, tri sans accents et listes de lecture
#include "test_check.h"

#include "radio/playlist.h"
#include "radio/text.h"

using namespace webradio;

int main() {
    CHECK(icyStreamTitle("StreamTitle='Miles Davis - So What';StreamUrl='';") ==
          "Miles Davis - So What");
    // Apostrophes dans le titre
    CHECK(icyStreamTitle("StreamTitle='L'Été - C'est fini';") == "L'Été - C'est fini");
    CHECK(icyStreamTitle("StreamTitle='';").empty());
    CHECK(icyStreamTitle("StreamUrl='x';").empty());
    CHECK(icyStreamTitle("StreamTitle='Sans fin").find("Sans fin") == 0);
    // Latin-1 converti, UTF-8 conservé
    CHECK(icyStreamTitle("StreamTitle='Caf\xE9';") == "Caf\xC3\xA9");
    CHECK(icyStreamTitle("StreamTitle='Caf\xC3\xA9';") == "Caf\xC3\xA9");
    CHECK(isValidUtf8("abc \xE2\x80\x93"));
    CHECK(!isValidUtf8("\xC3"));
    CHECK(!isValidUtf8("\xC0\xAF"));   // forme surlongue

    CHECK(formatTitle("Miles Davis - So What") == "Miles Davis \xE2\x80\x93 So What");
    CHECK(formatTitle("A - B - C") == "A \xE2\x80\x93 B - C");
    CHECK(formatTitle("Journal de 20 h") == "Journal de 20 h");
    CHECK(formatTitle(" - ").empty());
    CHECK(formatTitle(" - Titre") == "- Titre");

    CHECK(foldForSort("\xC3\x89quateur") == "equateur");
    CHECK(foldForSort("\xC3\x8Eles C\xC3\xB4te") == "iles cote");
    CHECK(foldForSort("\xC5\x92uvre") == "oeuvre");

    CHECK(isWebUrl("HTTPS://exemple.fr/flux"));
    CHECK(!isWebUrl("file:///etc/passwd"));
    CHECK(!isWebUrl("ftp://exemple.fr"));
    CHECK(isPlaylistUrl("http://a/b.pls?x=1"));
    CHECK(isPlaylistUrl("http://a/b.M3U"));
    CHECK(!isPlaylistUrl("http://a/b.m3u8"));
    CHECK(!isPlaylistUrl("http://a/flux"));
    CHECK(firstPlaylistEntry("[playlist]\r\nNumberOfEntries=1\r\nFile1=http://a/flux\r\n") ==
          "http://a/flux");
    CHECK(firstPlaylistEntry("#EXTM3U\n#EXTINF:-1,Radio\nhttps://b/flux\n") == "https://b/flux");
    CHECK(firstPlaylistEntry("File1=file:///etc/passwd\n").empty());

    return TEST_RESULT();
}
