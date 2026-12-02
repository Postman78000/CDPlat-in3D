// MetadataResolver (EF-ID-01 à 08) : table de cas, fonction pure, sans fichier.
// Exigences couvertes : EF-ID-02 à 08, ENF-08, ENF-16

#include "test_check.h"
#include "usb/library/metadata_resolver.h"
#include "usb/library/text.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace cdpusb;

namespace {

int g_cases = 0;
const char* g_case = "";

void begin(const char* name) {
    ++g_cases;
    g_case = name;
}

void expectText(const std::string& actual, const std::string& expected, int line) {
    if (actual != expected) {
        std::fprintf(stderr, "tests/test_usb_metadata.cpp:%d: ECHEC (%s) : « %s » au lieu de « %s »\n",
                     line, g_case, actual.c_str(), expected.c_str());
        ++g_testFailures;
    }
}

void expectNumber(long actual, long expected, int line) {
    if (actual != expected) {
        std::fprintf(stderr, "tests/test_usb_metadata.cpp:%d: ECHEC (%s) : %ld au lieu de %ld\n",
                     line, g_case, actual, expected);
        ++g_testFailures;
    }
}

#define EXPECT_TEXT(actual, expected) expectText((actual), (expected), __LINE__)
#define EXPECT_NUM(actual, expected) expectNumber((actual), (expected), __LINE__)

ResolverFile file(const std::string& path, RawTags tags = RawTags()) {
    return ResolverFile{path, std::move(tags)};
}

RawTags tags(const char* title, const char* artist, const char* album, int track = 0) {
    RawTags t;
    t.title = title;
    t.artist = artist;
    t.album = album;
    t.track = track;
    return t;
}

ResolvedTrack one(const std::string& path, RawTags t = RawTags()) {
    return resolveTracks("Ma clé", {file(path, std::move(t))})[0];
}

void testTags() {
    begin("étiquettes complètes");
    RawTags t = tags("So What", "Miles Davis", "Kind of Blue", 1);
    t.albumArtist = "Miles Davis Quintet";
    t.genre = "Jazz";
    t.year = 1959;
    t.disc = 1;
    t.duration = 561.5;
    const ResolvedTrack r = one("a/b/zzz.flac", t);
    EXPECT_TEXT(r.title.value, "So What");
    EXPECT_TEXT(r.artist.value, "Miles Davis");
    EXPECT_TEXT(r.albumArtist.value, "Miles Davis Quintet");
    EXPECT_TEXT(r.album.value, "Kind of Blue");
    EXPECT_TEXT(r.genre.value, "Jazz");
    EXPECT_NUM(r.track.value, 1);
    EXPECT_NUM(r.disc.value, 1);
    EXPECT_NUM(r.year.value, 1959);
    EXPECT_NUM(r.title.confidence, 100);
    CHECK(r.title.source == Source::Tag);
    CHECK(r.albumArtist.source == Source::Tag);
    CHECK(r.duration == 561.5);

    begin("étiquettes vides, chemin Artiste/Album/NN - Titre");
    const ResolvedTrack d = one("Miles Davis/Kind of Blue/03 - Freddie Freeloader.mp3");
    EXPECT_TEXT(d.artist.value, "Miles Davis");
    EXPECT_TEXT(d.album.value, "Kind of Blue");
    EXPECT_TEXT(d.title.value, "Freddie Freeloader");
    EXPECT_NUM(d.track.value, 3);
    CHECK(d.artist.source == Source::Folder);
    EXPECT_NUM(d.artist.confidence, 70);
    CHECK(d.album.source == Source::Folder);
    CHECK(d.title.source == Source::File);
    EXPECT_NUM(d.title.confidence, 50);
    EXPECT_TEXT(d.albumArtist.value, "Miles Davis");

    begin("champs résolus séparément : titre en étiquette, artiste au dossier");
    RawTags only;
    only.title = "Titre étiqueté";
    const ResolvedTrack s = one("Artiste/Album/07 - Autre.mp3", only);
    EXPECT_TEXT(s.title.value, "Titre étiqueté");
    CHECK(s.title.source == Source::Tag);
    EXPECT_TEXT(s.artist.value, "Artiste");
    CHECK(s.artist.source == Source::Folder);
    EXPECT_NUM(s.track.value, 7);
    CHECK(s.track.source == Source::File);

    begin("l'étiquette d'album l'emporte sur le dossier");
    RawTags a;
    a.album = "Vrai album";
    const ResolvedTrack e = one("Artiste/Faux album/01 - T.mp3", a);
    EXPECT_TEXT(e.album.value, "Vrai album");
    CHECK(e.album.source == Source::Tag);
}

void testFileNamePatterns() {
    begin("motif NN - Artiste - Titre");
    const ResolvedTrack a = one("03 - Miles Davis - So What.mp3");
    EXPECT_NUM(a.track.value, 3);
    EXPECT_TEXT(a.artist.value, "Miles Davis");
    EXPECT_TEXT(a.title.value, "So What");

    begin("motif D-NN Titre");
    const ResolvedTrack b = one("Art/Alb/2-05 Blue in Green.flac");
    EXPECT_NUM(b.disc.value, 2);
    EXPECT_NUM(b.track.value, 5);
    EXPECT_TEXT(b.title.value, "Blue in Green");

    begin("D-NN avec un titre contenant un tiret");
    const ResolvedTrack b2 = one("Art/Alb/1-02 Blue - Live.flac");
    EXPECT_NUM(b2.disc.value, 1);
    EXPECT_NUM(b2.track.value, 2);
    EXPECT_TEXT(b2.title.value, "Blue - Live");

    begin("DNN - Titre : deux fichiers du dossier le suivent");
    const auto dnn = resolveTracks("K", {file("A/B/101 - Un.mp3"), file("A/B/102 - Deux.mp3")});
    EXPECT_NUM(dnn[0].disc.value, 1);
    EXPECT_NUM(dnn[0].track.value, 1);
    EXPECT_NUM(dnn[1].track.value, 2);
    EXPECT_TEXT(dnn[1].title.value, "Deux");

    begin("DNN - Titre ambigu : un seul fichier, les chiffres font partie du titre [P6]");
    const ResolvedTrack lone = one("A/B/101 - Dalmatiens.mp3");
    EXPECT_NUM(lone.track.value, 0);
    EXPECT_NUM(lone.disc.value, 0);
    EXPECT_TEXT(lone.title.value, "101 - Dalmatiens");
    EXPECT_TEXT(lone.artist.value, "A");

    begin("deux fichiers DNN dans des dossiers différents ne s'appuient pas");
    const auto split = resolveTracks("K", {file("A/B/201 - X.mp3"), file("A/C/202 - Y.mp3")});
    EXPECT_NUM(split[0].track.value, 0);
    EXPECT_TEXT(split[1].title.value, "202 - Y");

    begin("NN. Titre");
    const ResolvedTrack c = one("07. Flamenco Sketches.mp3");
    EXPECT_NUM(c.track.value, 7);
    EXPECT_TEXT(c.title.value, "Flamenco Sketches");

    begin("NN_Titre");
    const ResolvedTrack u = one("08_All_Blues.mp3");
    EXPECT_NUM(u.track.value, 8);
    EXPECT_TEXT(u.title.value, "All Blues");

    begin("NN Titre");
    const ResolvedTrack sp = one("09 Teru.mp3");
    EXPECT_NUM(sp.track.value, 9);
    EXPECT_TEXT(sp.title.value, "Teru");

    begin("NN-Titre sans espaces");
    const ResolvedTrack dash = one("01-Intro.mp3");
    EXPECT_NUM(dash.track.value, 1);
    EXPECT_TEXT(dash.title.value, "Intro");

    begin("motif Artiste - Titre");
    const ResolvedTrack at = one("Nina Simone - Feeling Good.mp3");
    EXPECT_TEXT(at.artist.value, "Nina Simone");
    EXPECT_TEXT(at.title.value, "Feeling Good");
    EXPECT_NUM(at.track.value, 0);
    CHECK(at.artist.source == Source::File);

    begin("titre seul");
    const ResolvedTrack t = one("Feeling Good.mp3");
    EXPECT_TEXT(t.title.value, "Feeling Good");
    EXPECT_TEXT(t.artist.value, kUnknownArtist);
    CHECK(t.artist.source == Source::Fallback);
    EXPECT_NUM(t.artist.confidence, 0);

    begin("nom sans espace : les points deviennent des espaces");
    const ResolvedTrack dots = one("03.Miles.Davis.So.What.mp3");
    EXPECT_NUM(dots.track.value, 3);
    EXPECT_TEXT(dots.title.value, "Miles Davis So What");

    begin("points conservés : R.E.M. et Mr. Tambourine Man");
    const ResolvedTrack rem = one("R.E.M. - Losing My Religion.mp3");
    EXPECT_TEXT(rem.artist.value, "R.E.M.");
    const ResolvedTrack mr = one("Mr. Tambourine Man.mp3");
    EXPECT_TEXT(mr.title.value, "Mr. Tambourine Man");

    begin("sigle sans espace : R.E.M. n'est pas coupé");
    const ResolvedTrack acro = one("R.E.M./Out of Time/01 - Radio Song.mp3");
    EXPECT_TEXT(acro.artist.value, "R.E.M.");

    begin("un nombre de 4 chiffres n'est jamais un numéro de piste");
    const ResolvedTrack y = one("1979.mp3");
    EXPECT_NUM(y.track.value, 0);
    EXPECT_TEXT(y.title.value, "1979");
    const ResolvedTrack y2 = one("2001 - Odyssee.mp3");
    EXPECT_NUM(y2.track.value, 0);
    EXPECT_TEXT(y2.title.value, "2001 - Odyssee");
    CHECK(y2.artist.source == Source::Fallback);

    begin("10cc : chiffres suivis de lettres, pas un numéro");
    const ResolvedTrack cc = one("10cc - Dreadlock Holiday.mp3");
    EXPECT_NUM(cc.track.value, 0);
    EXPECT_TEXT(cc.artist.value, "10cc");
    EXPECT_TEXT(cc.title.value, "Dreadlock Holiday");

    begin("deux chiffres et un espace : numéro de piste (cas ambigu connu)");
    const ResolvedTrack lb = one("99 Luftballons.mp3");
    EXPECT_NUM(lb.track.value, 99);
    EXPECT_TEXT(lb.title.value, "Luftballons");

    begin("NN - Titre - Suite : le motif du cahier prend « Titre » pour l'artiste");
    const ResolvedTrack lv = one("04 - Blue - Live.mp3");
    EXPECT_NUM(lv.track.value, 4);
    EXPECT_TEXT(lv.artist.value, "Blue");
    EXPECT_TEXT(lv.title.value, "Live");

    begin("nom de fichier réduit à des chiffres : repli sur le nom");
    const ResolvedTrack num = one("03.mp3");
    EXPECT_TEXT(num.title.value, "03");

    begin("mentions de format retirées du nom de fichier");
    const ResolvedTrack br = one("05 - Titre [FLAC] [320].flac");
    EXPECT_TEXT(br.title.value, "Titre");
    EXPECT_NUM(br.track.value, 5);

    begin("année entre parenthèses extraite du nom de fichier");
    const ResolvedTrack py = one("Titre (1999).mp3");
    EXPECT_TEXT(py.title.value, "Titre");
    EXPECT_NUM(py.year.value, 1999);
    CHECK(py.year.source == Source::File);
}

void testFolderPatterns() {
    begin("dossier Artiste - Album (2001)");
    const ResolvedTrack a = one("Musique/Daft Punk - Discovery (2001)/01 - One More Time.mp3");
    EXPECT_TEXT(a.artist.value, "Daft Punk");
    EXPECT_TEXT(a.album.value, "Discovery");
    EXPECT_NUM(a.year.value, 2001);
    CHECK(a.year.source == Source::Folder);

    begin("le motif du dossier prime sur le grand-parent");
    const ResolvedTrack b = one("Musique/Artiste - Album/01 - Titre.mp3");
    EXPECT_TEXT(b.artist.value, "Artiste");
    EXPECT_TEXT(b.album.value, "Album");

    begin("dossier Artiste - 2001 - Album");
    const ResolvedTrack c = one("Artiste - 2001 - Album/01.mp3");
    EXPECT_TEXT(c.artist.value, "Artiste");
    EXPECT_NUM(c.year.value, 2001);
    EXPECT_TEXT(c.album.value, "Album");

    begin("dossier [2001] Album sous le dossier de l'artiste");
    const ResolvedTrack d = one("Artiste/[2001] Album/01 - T.mp3");
    EXPECT_TEXT(d.artist.value, "Artiste");
    EXPECT_NUM(d.year.value, 2001);
    EXPECT_TEXT(d.album.value, "Album");

    begin("dossier 2001 - Album : l'année n'est pas un artiste");
    const ResolvedTrack d2 = one("Artiste/2001 - Album/01 - T.mp3");
    EXPECT_TEXT(d2.artist.value, "Artiste");
    EXPECT_NUM(d2.year.value, 2001);
    EXPECT_TEXT(d2.album.value, "Album");

    begin("mentions [FLAC] et [320] retirées du dossier");
    const ResolvedTrack e = one("Artiste/Album [FLAC] [320]/01 - T.flac");
    EXPECT_TEXT(e.album.value, "Album");

    begin("soulignés du dossier");
    const ResolvedTrack f = one("Artiste/Mon_Super_Album/01 - T.mp3");
    EXPECT_TEXT(f.album.value, "Mon Super Album");

    begin("piste à la racine : rien ne vient des dossiers");
    const ResolvedTrack g = one("Titre seul.mp3");
    EXPECT_TEXT(g.album.value, "Ma clé");
    CHECK(g.album.source == Source::Fallback);
    EXPECT_TEXT(g.artist.value, kUnknownArtist);

    begin("grand-parent à la racine : pas d'artiste");
    const ResolvedTrack h = one("Album/01 - Titre.mp3");
    EXPECT_TEXT(h.album.value, "Album");
    EXPECT_TEXT(h.artist.value, kUnknownArtist);
    EXPECT_TEXT(h.albumArtist.value, kUnknownArtist);

    begin("dossiers profonds : seuls le parent et le grand-parent comptent");
    const ResolvedTrack i = one("a/b/c/d/Artiste/Album/01.mp3");
    EXPECT_TEXT(i.artist.value, "Artiste");
    EXPECT_TEXT(i.album.value, "Album");

    begin("sous-dossier de disque CD2 : disque lu, album un niveau plus haut");
    const ResolvedTrack j = one("Artiste/Album/CD2/01 - Titre.flac");
    EXPECT_NUM(j.disc.value, 2);
    CHECK(j.disc.source == Source::Folder);
    EXPECT_TEXT(j.album.value, "Album");
    EXPECT_TEXT(j.artist.value, "Artiste");
    EXPECT_TEXT(j.albumDir, "Artiste/Album");

    begin("variantes de dossiers de disque");
    EXPECT_NUM(discNumberOfFolder("CD1"), 1);
    EXPECT_NUM(discNumberOfFolder("cd 2"), 2);
    EXPECT_NUM(discNumberOfFolder("Disc 3"), 3);
    EXPECT_NUM(discNumberOfFolder("Disque 04"), 4);
    EXPECT_NUM(discNumberOfFolder("DISC_5"), 5);
    EXPECT_NUM(discNumberOfFolder("CD"), 0);
    EXPECT_NUM(discNumberOfFolder("Discography"), 0);
    EXPECT_NUM(discNumberOfFolder("CD1 Bonus"), 0);

    begin("albumDirOf");
    EXPECT_TEXT(albumDirOf("A/B/CD1"), "A/B");
    EXPECT_TEXT(albumDirOf("CD1"), "");
    EXPECT_TEXT(albumDirOf("A/B"), "A/B");
    EXPECT_TEXT(albumDirOf(""), "");

    begin("l'étiquette de disque prime sur le dossier");
    RawTags t;
    t.disc = 3;
    const ResolvedTrack k = one("A/B/CD1/01.mp3", t);
    EXPECT_NUM(k.disc.value, 3);
    CHECK(k.disc.source == Source::Tag);
}

void testNormalize() {
    begin("normalizeName");
    int year = 0;
    EXPECT_TEXT(normalizeName("  Un   nom  "), "Un nom");
    EXPECT_TEXT(normalizeName("A_B_C"), "A B C");
    EXPECT_TEXT(normalizeName("Album (2001)", &year), "Album");
    EXPECT_NUM(year, 2001);
    EXPECT_TEXT(normalizeName("Album (1850)", &year), "Album (1850)");
    EXPECT_NUM(year, 0);
    EXPECT_TEXT(normalizeName("Album [WEB]"), "Album");
    EXPECT_TEXT(normalizeName("Album [Live]"), "Album [Live]");
    EXPECT_TEXT(normalizeName("[2001] Album"), "[2001] Album");
    EXPECT_TEXT(normalizeName("Artiste.Album.Titre"), "Artiste Album Titre");
    EXPECT_TEXT(normalizeName("Artiste. Album"), "Artiste. Album");
    EXPECT_TEXT(normalizeName("Album -"), "Album");
}

void testCoherence() {
    begin("compilation : plusieurs artistes, même album");
    const auto comp = resolveTracks("K", {file("V/Hits/01.mp3", tags("A", "Alice", "Hits")),
                                          file("V/Hits/02.mp3", tags("B", "Bob", "Hits")),
                                          file("V/Hits/03.mp3", tags("C", "Alice", "Hits"))});
    for (const ResolvedTrack& r : comp) {
        EXPECT_TEXT(r.albumArtist.value, kVariousArtists);
        CHECK(r.albumArtist.source == Source::Coherence);
    }
    EXPECT_TEXT(comp[1].artist.value, "Bob");

    begin("compilation évitée quand ALBUMARTIST est renseigné");
    RawTags x = tags("A", "Alice", "Hits");
    x.albumArtist = "Le collectif";
    RawTags y = tags("B", "Bob", "Hits");
    y.albumArtist = "Le collectif";
    const auto tagged = resolveTracks("K", {file("V/Hits/01.mp3", x), file("V/Hits/02.mp3", y)});
    EXPECT_TEXT(tagged[0].albumArtist.value, "Le collectif");
    EXPECT_TEXT(tagged[1].albumArtist.value, "Le collectif");
    CHECK(tagged[0].albumArtist.source == Source::Tag);

    begin("un seul artiste : l'artiste de l'album est celui des pistes");
    const auto solo = resolveTracks("K", {file("V/Disque/01.mp3", tags("A", "Alice", "Disque")),
                                          file("V/Disque/02.mp3", tags("B", "Alice", "Disque"))});
    EXPECT_TEXT(solo[0].albumArtist.value, "Alice");
    EXPECT_TEXT(solo[1].albumArtist.value, "Alice");

    begin("ALBUMARTIST sur une piste seulement : les autres le reprennent");
    RawTags first = tags("A", "Alice", "Disque");
    first.albumArtist = "Alice & Co";
    const auto partial = resolveTracks("K", {file("V/Disque/01.mp3", first),
                                             file("V/Disque/02.mp3", tags("B", "Bob", "Disque"))});
    EXPECT_TEXT(partial[1].albumArtist.value, "Alice & Co");
    CHECK(partial[1].albumArtist.source == Source::Coherence);

    begin("deux dossiers de disques : un seul album");
    const auto discs = resolveTracks("K", {file("A/Alb/CD1/01 - X.mp3"), file("A/Alb/CD2/01 - Y.mp3")});
    EXPECT_TEXT(discs[0].albumDir, "A/Alb");
    EXPECT_TEXT(discs[1].albumDir, "A/Alb");
    EXPECT_TEXT(albumKeyOf(discs[0]), albumKeyOf(discs[1]));

    begin("même nom d'album dans deux dossiers : deux albums");
    const auto two = resolveTracks("K", {file("A/Hits/01.mp3", tags("A", "Alice", "Hits")),
                                         file("B/Hits/01.mp3", tags("A", "Bob", "Hits"))});
    CHECK(albumKeyOf(two[0]) != albumKeyOf(two[1]));

    begin("année : les pistes sans année prennent celle de l'album");
    RawTags withYear = tags("A", "Alice", "Disque");
    withYear.year = 1999;
    const auto years = resolveTracks("K", {file("V/Disque/01.mp3", withYear),
                                           file("V/Disque/02.mp3", tags("B", "Alice", "Disque"))});
    EXPECT_NUM(years[1].year.value, 1999);
    CHECK(years[1].year.source == Source::Coherence);

    begin("l'étiquette d'année prime sur celle du dossier");
    RawTags tagYear;
    tagYear.year = 1975;
    const ResolvedTrack ty = one("Artiste/Album (2001)/01.mp3", tagYear);
    EXPECT_NUM(ty.year.value, 1975);
}

void testSort() {
    begin("tri naturel des fichiers sans numéro : 2 avant 10");
    std::vector<ResolverFile> files = {file("A/B/Piste 10.mp3"), file("A/B/Piste 2.mp3"),
                                       file("A/B/Piste 1.mp3")};
    std::vector<ResolvedTrack> r = resolveTracks("K", files);
    std::sort(r.begin(), r.end(), trackLess);
    EXPECT_TEXT(r[0].relPath, "A/B/Piste 1.mp3");
    EXPECT_TEXT(r[1].relPath, "A/B/Piste 2.mp3");
    EXPECT_TEXT(r[2].relPath, "A/B/Piste 10.mp3");

    begin("tri des pistes par disque puis numéro");
    r = resolveTracks("K", {file("A/B/CD2/01 - c.mp3"), file("A/B/CD1/02 - b.mp3"),
                            file("A/B/CD1/01 - a.mp3")});
    std::sort(r.begin(), r.end(), trackLess);
    EXPECT_TEXT(r[0].title.value, "a");
    EXPECT_TEXT(r[1].title.value, "b");
    EXPECT_TEXT(r[2].title.value, "c");

    begin("tri : l'article initial et les accents sont ignorés");
    std::vector<ResolvedTrack> artists;
    for (const char* name : {"The Beatles", "Eagles", "Édith Piaf", "Abba", "Les Rita Mitsouko", "Zebda"}) {
        artists.push_back(one(std::string("x/") + name + "/y.mp3", tags("t", name, "al")));
    }
    std::sort(artists.begin(), artists.end(), trackLess);
    EXPECT_TEXT(artists[0].artist.value, "Abba");
    EXPECT_TEXT(artists[1].artist.value, "The Beatles");
    EXPECT_TEXT(artists[2].artist.value, "Eagles");
    EXPECT_TEXT(artists[3].artist.value, "Édith Piaf");
    EXPECT_TEXT(artists[4].artist.value, "Les Rita Mitsouko");
    EXPECT_TEXT(artists[5].artist.value, "Zebda");

    begin("tri des albums d'un artiste par année");
    RawTags late = tags("t", "Art", "Zeta");
    late.year = 2010;
    RawTags early = tags("t", "Art", "Alpha");
    early.year = 2020;
    std::vector<ResolvedTrack> albums = resolveTracks("K", {file("Art/Alpha/1.mp3", early),
                                                            file("Art/Zeta/1.mp3", late)});
    std::sort(albums.begin(), albums.end(), trackLess);
    EXPECT_TEXT(albums[0].album.value, "Zeta");
    EXPECT_TEXT(albums[1].album.value, "Alpha");

    begin("tri : pistes numérotées avant les pistes sans numéro");
    r = resolveTracks("K", {file("A/B/Bonus.mp3"), file("A/B/02 - Deux.mp3"), file("A/B/01 - Un.mp3")});
    std::sort(r.begin(), r.end(), trackLess);
    EXPECT_TEXT(r[0].title.value, "Un");
    EXPECT_TEXT(r[2].title.value, "Bonus");
}

void testRobustness() {
    begin("nom non UTF-8 : « ? » au lieu du texte invalide (ENF-08)");
    const std::string name = std::string("Artiste/Album/01 - Caf\xE9.mp3");
    const ResolvedTrack r = one(name);
    EXPECT_TEXT(r.title.value, "Caf?");
    CHECK(isValidUtf8(r.title.value));
    EXPECT_TEXT(r.relPath, name);

    begin("nom démesuré : pas de plantage (ENF-16)");
    const std::string longName(5000, 'a');
    const ResolvedTrack big = one("Artiste/" + longName + "/01 - " + longName + ".mp3");
    CHECK(big.title.value.size() <= kMaxTextBytes);
    CHECK(big.album.value.size() <= kMaxTextBytes);

    begin("nom plein d'espaces et de tirets");
    const std::string messy(2000, '-');
    const ResolvedTrack m = one(messy + " - " + messy + ".mp3");
    CHECK(m.title.value.size() <= kMaxTextBytes);

    begin("liste vide");
    CHECK(resolveTracks("K", {}).empty());

    begin("chemin vide ou sans nom : pas de plantage");
    const ResolvedTrack empty = one("");
    CHECK(empty.title.value.size() <= kMaxTextBytes);
}

} // namespace

int main() {
    testTags();
    testFileNamePatterns();
    testFolderPatterns();
    testNormalize();
    testCoherence();
    testSort();
    testRobustness();
    std::printf("%d cas de résolution\n", g_cases);
    CHECK(g_cases >= 40);
    return TEST_RESULT();
}
