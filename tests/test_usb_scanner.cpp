// LibraryScanner, lecture des étiquettes et index de navigation : arbre de fichiers
// réels étiquetés avec TagLib, scan complet et incrémental, annulation, fichiers
// cachés, liens, profondeur, fichiers corrompus.
// Exigences couvertes : EF-SRC-09 à 11, EF-ID-01, EF-PLY-01, EF-PLY-14, ENF-08, ENF-11, ENF-16

#include "core/platform.h"
#include "test_check.h"
#include "usb/library/formats.h"
#include "usb/library/library_index.h"
#include "usb/library/metadata_resolver.h"
#include "usb/library/scanner.h"
#include "usb/library/tag_reader.h"
#include "usb/library/text.h"
#include "usb_io_support.h"
#include "usb_library_support.h"

#include <taglib/id3v2tag.h>
#include <taglib/mpegfile.h>
#include <taglib/textidentificationframe.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <map>
#include <mutex>
#include <set>
#include <thread>

using namespace cdpusb;
using namespace usbtest;

namespace {

struct Collected {
    std::mutex mutex;
    std::vector<std::vector<IndexedTrack>> batches;
    std::vector<std::string> removed;
    std::vector<size_t> progress;
    int finished{0};
    ScanStats stats;
    LibraryIndex index;

    ScanCallbacks callbacks() {
        ScanCallbacks c;
        c.onTracks = [this](const std::vector<IndexedTrack>& tracks) {
            std::lock_guard<std::mutex> lock(mutex);
            batches.push_back(tracks);
            index.apply(tracks);
        };
        c.onRemoved = [this](const std::vector<std::string>& paths) {
            std::lock_guard<std::mutex> lock(mutex);
            removed.insert(removed.end(), paths.begin(), paths.end());
            index.remove(paths);
        };
        c.onProgress = [this](size_t files) {
            std::lock_guard<std::mutex> lock(mutex);
            progress.push_back(files);
        };
        c.onFinished = [this](const ScanStats& s) {
            std::lock_guard<std::mutex> lock(mutex);
            stats = s;
            ++finished;
        };
        return c;
    }
};

ScanOptions options(const fs::path& root, const std::string& key = "K1") {
    ScanOptions o;
    o.keyId = key;
    o.keyLabel = "Ma clé";
    o.root = root;
    return o;
}

std::set<std::string> pathsOf(const LibrarySnapshot& snap) {
    std::set<std::string> paths;
    for (const ResolvedTrack& t : snap.tracks) {
        paths.insert(t.relPath);
    }
    return paths;
}

const ResolvedTrack* find(const LibrarySnapshot& snap, const std::string& path) {
    for (const ResolvedTrack& t : snap.tracks) {
        if (t.relPath == path) {
            return &t;
        }
    }
    return nullptr;
}

void buildTree(const fs::path& root) {
    Tags soWhat;
    soWhat.title = "So What";
    soWhat.artist = "Miles Davis";
    soWhat.album = "Kind of Blue";
    soWhat.track = 1;
    soWhat.year = 1959;
    CHECK(makeTrack(root, "Miles Davis/Kind of Blue/01 - So What.flac", "sinus1.flac", soWhat));
    CHECK(makeTrack(root, "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac", "sinus2.flac"));
    Tags alice;
    alice.title = "A";
    alice.artist = "Alice";
    alice.album = "Hits";
    Tags bob = alice;
    bob.title = "B";
    bob.artist = "Bob";
    CHECK(makeTrack(root, "Compil/Hits/01.mp3", "sinus1.mp3", alice));
    CHECK(makeTrack(root, "Compil/Hits/02.mp3", "sinus2.mp3", bob));
    CHECK(makeTrack(root, "Artiste/Album 2/CD1/01 - Un.ogg", "sinus1.ogg"));
    CHECK(makeTrack(root, "Artiste/Album 2/CD2/01 - Deux.ogg", "sinus2.ogg"));
    CHECK(makeTrack(root, "Piste racine.wav", "sinus1.wav"));
    writeFile(root / "Mix" / "vide.flac", "");
    CHECK(copyTrack(root, "Mix/corrompu.mp3", "corrompu.mp3"));
    CHECK(makeTrack(root, "d1/d2/d3/d4/d5/d6/d7/d8/profond.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root, "d1/d2/d3/d4/d5/d6/d7/d8/d9/trop.mp3", "sinus1.mp3"));

    // À ignorer (EF-SRC-10)
    CHECK(makeTrack(root, ".cache/cache.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root, "System Volume Information/x.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root, "$RECYCLE.BIN/x.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root, ".Trash-1000/x.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root, "Miles Davis/._01 - So What.flac", "sinus1.flac"));
    CHECK(makeTrack(root, "Miles Davis/Kind of Blue/.cache.flac", "sinus1.flac"));
    writeFile(root / "Miles Davis" / "cover.jpg", "jpeg");
    writeFile(root / "notes.txt", "texte");
    writeFile(root / "Mix" / "ancien.wma", "wma");
    writeFile(root / "Mix" / "disque.dsf", "dsd");
}

std::set<std::string> expectedPaths() {
    return {"Miles Davis/Kind of Blue/01 - So What.flac",
            "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac",
            "Compil/Hits/01.mp3",
            "Compil/Hits/02.mp3",
            "Artiste/Album 2/CD1/01 - Un.ogg",
            "Artiste/Album 2/CD2/01 - Deux.ogg",
            "Piste racine.wav",
            "Mix/vide.flac",
            "Mix/corrompu.mp3",
            "d1/d2/d3/d4/d5/d6/d7/d8/profond.mp3"};
}

void testFullScan() {
    TempDir root("lib");
    buildTree(root.path());
    TempDir state("state");
    std::string error;
    auto store = Store::open(state / "usb.db", error);
    CHECK(store != nullptr);
    LibraryScanner scanner(store.get());
    Collected got;
    const ScanStats stats = scanner.run(options(root.path()), got.callbacks());

    CHECK(!stats.failed && !stats.cancelled);
    CHECK(got.finished == 1);
    CHECK(stats.files == expectedPaths().size());
    CHECK(stats.tagReads == stats.files);
    CHECK(stats.reused == 0);
    CHECK(stats.skipped >= 1);                           // le dossier trop profond

    const auto snap = got.index.snapshot();
    // Les fichiers vides ou corrompus sont gardés (ils pourront être lus) : seuls
    // ceux que le scan a vus manquent à l'appel
    CHECK(pathsOf(*snap) == expectedPaths());
    std::set<std::string> stored;
    for (const IndexedTrack& t : store->loadKey("K1")) {
        stored.insert(t.relPath);
    }
    CHECK(stored == expectedPaths());                    // le Store a les mêmes pistes

    // Étiquettes lues
    const ResolvedTrack* so = find(*snap, "Miles Davis/Kind of Blue/01 - So What.flac");
    CHECK(so != nullptr);
    if (so) {
        CHECK(so->title.value == "So What" && so->title.source == Source::Tag);
        CHECK(so->artist.value == "Miles Davis");
        CHECK(so->album.value == "Kind of Blue");
        CHECK(so->track.value == 1);
        CHECK(so->year.value == 1959);
        CHECK(so->duration > 0.5);                       // la durée vient du fichier
        CHECK(so->albumArtist.value == "Miles Davis");
    }
    // Sans étiquettes : le chemin
    const ResolvedTrack* freddie = find(*snap, "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac");
    CHECK(freddie != nullptr);
    if (freddie) {
        CHECK(freddie->title.value == "Freddie Freeloader" && freddie->title.source == Source::File);
        CHECK(freddie->artist.value == "Miles Davis" && freddie->artist.source == Source::Folder);
        CHECK(freddie->album.value == "Kind of Blue");
        CHECK(freddie->track.value == 2);
        CHECK(freddie->year.value == 1959);              // l'album a une année
    }
    // Compilation
    const ResolvedTrack* hits = find(*snap, "Compil/Hits/02.mp3");
    CHECK(hits && hits->albumArtist.value == kVariousArtists && hits->artist.value == "Bob");
    // Disques
    const ResolvedTrack* cd2 = find(*snap, "Artiste/Album 2/CD2/01 - Deux.ogg");
    CHECK(cd2 && cd2->disc.value == 2 && cd2->album.value == "Album 2" && cd2->artist.value == "Artiste");
    const ResolvedTrack* cd1 = find(*snap, "Artiste/Album 2/CD1/01 - Un.ogg");
    CHECK(cd1 && cd1->disc.value == 1 && cd1->albumDir == "Artiste/Album 2");
    // Racine
    const ResolvedTrack* rootTrack = find(*snap, "Piste racine.wav");
    CHECK(rootTrack && rootTrack->album.value == "Ma clé" && rootTrack->artist.value == kUnknownArtist);
    // Fichier vide : listé, titre tiré du nom
    const ResolvedTrack* empty = find(*snap, "Mix/vide.flac");
    CHECK(empty && empty->title.value == "vide" && empty->duration == 0.0);

    // Navigation : artistes triés sans casse ni article, albums, pistes
    std::vector<std::string> artists;
    for (const ArtistEntry& a : snap->artists) {
        artists.push_back(a.name);
    }
    CHECK(artists == (std::vector<std::string>{"Artiste", kUnknownArtist, kVariousArtists, "d7",
                                               "Miles Davis"}));
    // Les albums de l'artiste inconnu : les dossiers racine
    CHECK(snap->albums.size() >= 5);
    // Albums du premier artiste : un seul, avec ses deux disques dans l'ordre
    const ArtistEntry& first = snap->artists[0];
    CHECK(first.albums.size() == 1);
    const AlbumEntry& album2 = snap->albums[first.albums[0]];
    CHECK(album2.title == "Album 2" && album2.tracks.size() == 2);
    CHECK(snap->tracks[album2.tracks[0]].disc.value == 1);
    CHECK(snap->tracks[album2.tracks[1]].disc.value == 2);

    // Portées (EF-PLY-14)
    CHECK(snap->scope(ScopeKind::Key, "").size() == expectedPaths().size());
    const auto miles = snap->scope(ScopeKind::Artist, "miles DAVIS");
    CHECK(miles.size() == 2);
    if (miles.size() == 2) {
        CHECK(miles[0].path == "Miles Davis/Kind of Blue/01 - So What.flac");
        CHECK(miles[1].path == "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac");
        CHECK(miles[0].albumKey == miles[1].albumKey);
    }
    CHECK(snap->scope(ScopeKind::Album, miles.empty() ? "" : miles[0].albumKey).size() == 2);
    const auto folder = snap->scope(ScopeKind::Folder, "Artiste");
    CHECK(folder.size() == 2 && folder[0].path.find("CD1") != std::string::npos);
    CHECK(snap->scope(ScopeKind::Folder, "Inconnu").empty());
    CHECK(LibrarySnapshot::indexOf(miles, "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac") == 1);
    CHECK(LibrarySnapshot::indexOf(miles, "absent") == 0);

    // Vue Dossiers
    const FolderListing top = snap->folder("");
    CHECK(top.folders == (std::vector<std::string>{"Artiste", "Compil", "d1", "Miles Davis", "Mix"}));
    CHECK(top.tracks.size() == 1 && snap->tracks[top.tracks[0]].relPath == "Piste racine.wav");
    const FolderListing deep = snap->folder("Miles Davis/Kind of Blue");
    CHECK(deep.folders.empty() && deep.tracks.size() == 2);
    CHECK(snap->folder("Artiste/Album 2").folders == (std::vector<std::string>{"CD1", "CD2"}));
}

void testFirstFolderAndProgress() {
    TempDir root("first");
    buildTree(root.path());
    LibraryScanner scanner(nullptr);
    Collected got;
    ScanOptions o = options(root.path());
    o.firstDir = "Compil/Hits";
    scanner.run(o, got.callbacks());
    CHECK(!got.batches.empty());
    if (!got.batches.empty() && !got.batches[0].empty()) {
        // Le dossier de la dernière piste écoutée est lu avant les autres (EF-SRC-09)
        CHECK(got.batches[0][0].relPath.rfind("Compil/Hits/", 0) == 0);
    }
    // Progression : croissante, et des lots publiés avant la fin
    CHECK(!got.progress.empty());
    CHECK(std::is_sorted(got.progress.begin(), got.progress.end()));
    CHECK(got.progress.back() == expectedPaths().size());
    CHECK(got.batches.size() >= 5);

    // Dossier de départ inexistant ou hors de la clé : ignoré
    for (const char* bad : {"n'existe pas", "../hors", "Piste racine.wav"}) {
        Collected other;
        ScanOptions p = options(root.path());
        p.firstDir = bad;
        const ScanStats stats = LibraryScanner(nullptr).run(p, other.callbacks());
        CHECK(!stats.failed && stats.files == expectedPaths().size());
    }
}

void testIncremental() {
    TempDir root("incremental");
    buildTree(root.path());
    TempDir state("state");
    std::string error;
    auto store = Store::open(state / "usb.db", error);
    LibraryScanner scanner(store.get());
    const size_t total = expectedPaths().size();
    {
        Collected got;
        const ScanStats first = scanner.run(options(root.path()), got.callbacks());
        CHECK(first.tagReads == total);
    }
    // Deuxième scan : rien n'est relu (EF-SRC-11)
    {
        Collected got;
        const ScanStats second = scanner.run(options(root.path()), got.callbacks());
        CHECK(second.tagReads == 0 && second.reused == total);
        CHECK(second.removed == 0);
        CHECK(got.index.size() == total);                // l'index en mémoire est rempli aussi
    }
    // Un fichier modifié : seul lui est relu
    {
        std::ofstream out(root / "Miles Davis/Kind of Blue/02 - Freddie Freeloader.flac",
                          std::ios::binary | std::ios::app);
        out << "queue";
    }
    {
        Collected got;
        const ScanStats third = scanner.run(options(root.path()), got.callbacks());
        CHECK(third.tagReads == 1 && third.reused == total - 1);
    }
    // Un fichier disparu est retiré de l'index et du Store
    fs::remove(root / "Compil/Hits/02.mp3");
    {
        Collected got;
        const ScanStats fourth = scanner.run(options(root.path()), got.callbacks());
        CHECK(fourth.removed == 1 && fourth.tagReads == 0);
        CHECK(got.removed == std::vector<std::string>{"Compil/Hits/02.mp3"});
        CHECK(got.index.snapshot()->trackCount() == total - 1);
        CHECK(store->loadKey("K1").size() == total - 1);
        // L'album n'a plus qu'un artiste : la compilation disparaît sans relire le fichier
        const ResolvedTrack* hits = find(*got.index.snapshot(), "Compil/Hits/01.mp3");
        CHECK(hits && hits->albumArtist.value == "Alice");
        for (const IndexedTrack& t : store->loadKey("K1")) {
            if (t.relPath == "Compil/Hits/01.mp3") {
                CHECK(t.meta.albumArtist.value == "Alice");   // et le Store est à jour
            }
        }
    }
    // Un fichier ajouté
    Tags carol;
    carol.title = "C";
    carol.artist = "Carol";
    carol.album = "Hits";
    CHECK(makeTrack(root.path(), "Compil/Hits/03.mp3", "sinus3.mp3", carol));
    {
        Collected got;
        const ScanStats fifth = scanner.run(options(root.path()), got.callbacks());
        CHECK(fifth.tagReads == 1);
        const ResolvedTrack* hits = find(*got.index.snapshot(), "Compil/Hits/01.mp3");
        CHECK(hits && hits->albumArtist.value == kVariousArtists);   // les voisins se résolvent à nouveau
    }
    // Une autre clé ne voit pas l'index de la première
    {
        Collected got;
        const ScanStats other = scanner.run(options(root.path(), "K2"), got.callbacks());
        CHECK(other.tagReads == total);
    }
}

void testFailureAndCancel() {
    TempDir root("cancel");
    // Racine absente
    {
        Collected got;
        const ScanStats stats = LibraryScanner(nullptr).run(options(root / "n'existe pas"), got.callbacks());
        CHECK(stats.failed && got.finished == 1 && got.batches.empty());
    }
    // Racine qui est un fichier
    writeFile(root / "fichier", "x");
    {
        Collected got;
        CHECK(LibraryScanner(nullptr).run(options(root / "fichier"), got.callbacks()).failed);
    }
    // Annulation depuis le rappel de progression : le scan s'arrête
    for (int folder = 0; folder < 200; ++folder) {
        for (int file = 0; file < 5; ++file) {
            writeFile(root / "gros" / ("d" + std::to_string(folder)) / ("f" + std::to_string(file) + ".mp3"), "");
        }
    }
    LibraryScanner scanner(nullptr);
    ScanCallbacks callbacks;
    size_t seen = 0;
    callbacks.onProgress = [&](size_t files) {
        seen = files;
        if (files >= 15) {
            scanner.cancel();
        }
    };
    ScanStats result;
    callbacks.onFinished = [&](const ScanStats& stats) { result = stats; };
    scanner.run(options(root.path() / "gros"), callbacks);
    CHECK(result.cancelled);
    CHECK(seen >= 15 && seen < 1000);

    // Scan en fil séparé, annulé de l'extérieur : retour rapide
    Collected got;
    scanner.start(options(root.path() / "gros"), got.callbacks());
    scanner.cancel();
    const auto begin = std::chrono::steady_clock::now();
    scanner.wait();
    CHECK(std::chrono::steady_clock::now() - begin < std::chrono::seconds(5));
    CHECK(!scanner.running());
    // Relancé, il va au bout
    scanner.start(options(root.path() / "gros"), got.callbacks());
    scanner.wait();
    CHECK(!scanner.stats().cancelled && scanner.stats().files == 1000);
}

// Un scan bloqué (ici : un rappel qui ne revient pas, comme une lecture sur un partage
// perdu) est abandonné sans attendre, et ne rappelle plus rien ensuite (§3.4)
void testAbandonedScan() {
    TempDir root("abandon");
    for (int folder = 0; folder < 20; ++folder) {
        writeFile(root / ("d" + std::to_string(folder)) / "f.mp3", "");
    }
    // État partagé avec le fil abandonné, qui survit à cette fonction
    struct Shared {
        std::mutex mutex;
        std::condition_variable gate;
        bool released = false;
        std::atomic<int> calls{0};
        std::atomic<bool> inside{false};
    };
    auto shared = std::make_shared<Shared>();
    ScanCallbacks callbacks;
    callbacks.onTracks = [shared](const std::vector<IndexedTrack>&) {
        ++shared->calls;
        shared->inside = true;
        std::unique_lock<std::mutex> lock(shared->mutex);
        shared->gate.wait(lock, [&] { return shared->released; });
    };
    auto scanner = std::make_unique<LibraryScanner>(nullptr);
    scanner->start(options(root.path()), callbacks);
    CHECK(waitUntil([&] { return shared->inside.load(); }));
    const auto begin = std::chrono::steady_clock::now();
    CHECK(!scanner->stop(150));                           // pas revenu : abandonné
    CHECK(secondsSince(begin) < 0.6);
    scanner.reset();                                       // et le scanner peut disparaître
    {
        std::lock_guard<std::mutex> lock(shared->mutex);
        shared->released = true;
    }
    shared->gate.notify_all();
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CHECK(shared->calls == 1);                             // plus aucun rappel
}

void testLinks() {
    TempDir root("links");
    TempDir outside("outside");
    CHECK(makeTrack(root.path(), "Album/01.mp3", "sinus1.mp3"));
    CHECK(makeTrack(outside.path(), "dehors.mp3", "sinus1.mp3"));
    std::error_code ec;
    fs::create_directory_symlink(outside.path(), root / "sortie", ec);
    const bool outsideLink = !ec;
    ec.clear();
    fs::create_directory_symlink(root.path(), root / "Album" / "boucle", ec);
    const bool loopLink = !ec;
    ec.clear();
    fs::create_symlink(outside / "dehors.mp3", root / "Album" / "lien.mp3", ec);
    if (!outsideLink && !loopLink && ec) {
        std::printf("liens symboliques indisponibles ici : essai ignoré\n");
        return;
    }
    Collected got;
    const ScanStats stats = LibraryScanner(nullptr).run(options(root.path()), got.callbacks());
    // Ni sortie de la racine, ni boucle : une seule piste
    CHECK(pathsOf(*got.index.snapshot()) == std::set<std::string>{"Album/01.mp3"});
    CHECK(stats.files == 1);
}

void testNames() {
    TempDir root("names");
    CHECK(makeTrack(root.path(), "Épîque/Bête noire/01 - Été.mp3", "sinus1.mp3"));
    CHECK(makeTrack(root.path(), "日本語/アルバム/01 - 曲.mp3", "sinus2.mp3"));
#if !CDP_OS_WINDOWS
    // Octets non UTF-8 dans le nom d'un fichier (ENF-08)
    {
        const std::string raw = std::string("Mix/Caf\xE9.mp3");
        std::error_code ec;
        fs::create_directories(root / "Mix", ec);
        fs::copy_file(fixture("sinus1.mp3"), root.path() / "Mix" / fs::path(std::string("Caf\xE9.mp3")), ec);
        CHECK(!ec);
    }
#endif
    Collected got;
    LibraryScanner(nullptr).run(options(root.path()), got.callbacks());
    const auto snap = got.index.snapshot();
#if CDP_OS_WINDOWS
    CHECK(snap->trackCount() == 2);
#else
    CHECK(snap->trackCount() == 3);
    const ResolvedTrack* bad = find(*snap, "Mix/Caf\xE9.mp3");
    CHECK(bad != nullptr);
    if (bad) {
        CHECK(bad->title.value == "Caf?" && isValidUtf8(bad->title.value));
    }
#endif
    const ResolvedTrack* accents = find(*snap, "Épîque/Bête noire/01 - Été.mp3");
    CHECK(accents && accents->artist.value == "Épîque" && accents->album.value == "Bête noire" &&
          accents->title.value == "Été");
    const ResolvedTrack* japanese = find(*snap, "日本語/アルバム/01 - 曲.mp3");
    CHECK(japanese && japanese->artist.value == "日本語" && japanese->title.value == "曲");
}

#if CDP_OS_WINDOWS
void testLongPath() {
    // Chemin de plus de 260 caractères (ENF-11)
    TempDir root("long");
    std::wstring deep = root.path().wstring();
    int count = 0;
    while (deep.size() < 300) {
        deep += L"\\" + std::wstring(40, L'a' + static_cast<wchar_t>(count++ % 20));
    }
    const fs::path prefixed(L"\\\\?\\" + deep);
    std::error_code ec;
    fs::create_directories(prefixed, ec);
    CHECK(!ec);
    fs::copy_file(fixture("sinus1.mp3"), prefixed / L"01 - Longue.mp3", ec);
    CHECK(!ec);
    Collected got;
    const ScanStats stats = LibraryScanner(nullptr).run(options(root.path()), got.callbacks());
    CHECK(stats.files == 1);
}
#endif

void testTagReader() {
    TempDir root("tags");
    RawTags tags;
    // Fichier absent, vide, corrompu : pas de plantage, pas d'étiquettes
    CHECK(!readTags(root / "absent.mp3", tags) && tags.title.empty());
    writeFile(root / "vide.mp3", "");
    readTags(root / "vide.mp3", tags);
    CHECK(tags.title.empty());
    CHECK(copyTrack(root.path(), "c.mp3", "corrompu.mp3"));
    readTags(root / "c.mp3", tags);
    writeFile(root / "faux.flac", std::string(4096, 'f'));
    CHECK(!readTags(root / "faux.flac", tags));

    // Étiquettes complètes en FLAC, MP3 et Ogg
    Tags in;
    in.title = "Titre é";
    in.artist = "Artiste";
    in.album = "Album";
    in.albumArtist = "Artiste d'album";
    in.genre = "Jazz";
    in.track = 5;
    in.disc = 2;
    in.year = 1977;
    for (const char* name : {"sinus1.flac", "sinus1.mp3", "sinus1.ogg", "sinus1.opus"}) {
        CHECK(makeTrack(root.path(), std::string("t/") + name, name, in));
        RawTags got;
        CHECK(readTags(root / (std::string("t/") + name), got));
        CHECK(got.title == "Titre é");
        CHECK(got.artist == "Artiste");
        CHECK(got.album == "Album");
        CHECK(got.albumArtist == "Artiste d'album");
        CHECK(got.genre == "Jazz");
        CHECK(got.track == 5);
        CHECK(got.disc == 2);
        CHECK(got.year == 1977);
        CHECK(got.duration > 0.5);
    }

    // Textes démesurés et caractères de contrôle (ENF-16)
    Tags huge;
    huge.title = std::string(100000, 'x');
    huge.artist = "a\tb\nc";
    CHECK(makeTrack(root.path(), "huge.flac", "sinus1.flac", huge));
    RawTags got;
    CHECK(readTags(root / "huge.flac", got));
    CHECK(got.title.size() == kMaxTextBytes);
    CHECK(got.artist == "a b c");

    // MP3 : texte UTF-8 déclaré en Latin-1 (EF-ID-01) : lu en UTF-8
    CHECK(makeTrack(root.path(), "latin.mp3", "sinus1.mp3"));
    {
        TagLib::MPEG::File file((root / "latin.mp3").c_str());
        CHECK(file.isValid());
        TagLib::ID3v2::Tag* tag = file.ID3v2Tag(true);
        auto* frame = new TagLib::ID3v2::TextIdentificationFrame("TIT2", TagLib::String::Latin1);
        frame->setText(TagLib::String("Caf\xC3\xA9 \xE2\x82\xAC", TagLib::String::Latin1));
        tag->removeFrames("TIT2");
        tag->addFrame(frame);
        CHECK(file.save());
    }
    CHECK(readTags(root / "latin.mp3", got));
    CHECK(got.title == "Caf\xC3\xA9 \xE2\x82\xAC");

    // MP3 : texte Latin-1 déclaré Latin-1 : conservé
    CHECK(makeTrack(root.path(), "latin2.mp3", "sinus1.mp3"));
    {
        TagLib::MPEG::File file((root / "latin2.mp3").c_str());
        TagLib::ID3v2::Tag* tag = file.ID3v2Tag(true);
        auto* frame = new TagLib::ID3v2::TextIdentificationFrame("TIT2", TagLib::String::Latin1);
        frame->setText(TagLib::String("Caf\xE9", TagLib::String::Latin1));
        tag->removeFrames("TIT2");
        tag->addFrame(frame);
        CHECK(file.save());
    }
    CHECK(readTags(root / "latin2.mp3", got));
    CHECK(got.title == "Caf\xC3\xA9");

    // MP3 : UTF-8 annoncé mais octet invalide : le résultat reste du texte valide
    CHECK(makeTrack(root.path(), "invalide.mp3", "sinus1.mp3"));
    {
        TagLib::MPEG::File file((root / "invalide.mp3").c_str());
        TagLib::ID3v2::Tag* tag = file.ID3v2Tag(true);
        auto* frame = new TagLib::ID3v2::TextIdentificationFrame("TIT2", TagLib::String::UTF8);
        frame->setText(TagLib::String(TagLib::ByteVector("Caf\xE9 fin", 8), TagLib::String::UTF8));
        tag->removeFrames("TIT2");
        tag->addFrame(frame);
        CHECK(file.save());
    }
    CHECK(readTags(root / "invalide.mp3", got));
    std::printf("UTF-8 invalide lu comme : « %s »\n", got.title.c_str());
    CHECK(isValidUtf8(got.title));
    // TagLib rend un texte vide pour un UTF-8 invalide : le titre vient alors du nom du fichier
    CHECK(got.title.empty() || got.title.find("Caf") == 0);
}

} // namespace

// EF-FMT-01 : MP3, WAV et formats Apple acceptés, sans tenir compte de la casse
void testAcceptedFormats() {
    for (const char* name : {"a.mp3", "a.MP3", "a.wav", "a.WAV", "a.aif", "a.aiff", "a.AIFF",
                             "a.aifc", "a.m4a", "a.M4A", "a.m4b", "a.flac"}) {
        CHECK(isSupportedAudioFile(name));
    }
    for (const char* name : {"a.txt", "a.wma", "a.dsf", "a", "mp3"}) {
        CHECK(!isSupportedAudioFile(name));
    }
}

int main() {
    testAcceptedFormats();
    testTagReader();
    testFullScan();
    testFirstFolderAndProgress();
    testIncremental();
    testFailureAndCancel();
    testAbandonedScan();
    testLinks();
    testNames();
#if CDP_OS_WINDOWS
    testLongPath();
#endif
    return TEST_RESULT();
}
